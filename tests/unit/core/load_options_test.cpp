#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <zerox/testing/sample_records.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/testing/sample_builders.hpp>

namespace {

using zerox::core::Condition;
using zerox::testing::Cue;
using zerox::core::Error_code;
using zerox::core::Filter;
using zerox::core::Id;
using zerox::core::Junction;
using zerox::core::Load_options;
using zerox::core::Operator;
using zerox::testing::Recording;
using zerox::testing::Session;
using zerox::testing::Tip_shape;
using zerox::core::parse_load_options;
using zerox::core::validate;
using zerox::testing::a_cue;
using zerox::testing::a_session;
using zerox::testing::recordings_for_queries;

// Five rows, id order; mass 0.60 is shared by ids 2 and 5 to exercise a second sort key.
std::vector<Cue> make_rows() {
    const auto row = [](Id id, std::string name, double mass, Tip_shape tip) {
        Cue cue = a_cue(Id{7});
        cue.id = id;
        cue.name = std::move(name);
        cue.mass = mass;
        cue.tip = tip;
        return cue;
    };
    return {row(Id{1}, "Gara", 0.50, Tip_shape::dime),
            row(Id{2}, "Trial", 0.60, Tip_shape::nickel),
            row(Id{3}, "Gara long", 0.70, Tip_shape::dime),
            row(Id{4}, "Studio", 0.45, Tip_shape::nickel),
            row(Id{5}, "Alpha", 0.60, Tip_shape::dime)};
}

std::vector<std::int64_t> ids_for(std::string_view query) {
    auto options = parse_load_options<Cue>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = zerox::core::apply<Cue>(make_rows(), *options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    std::vector<std::int64_t> ids;
    for (const auto& cue : result->rows) {
        ids.push_back(cue.id.value);
    }
    return ids;
}

std::string invalid_field(std::string_view query) {
    auto options = parse_load_options<Cue>(query);
    EXPECT_FALSE(options.has_value()) << query;
    if (options.has_value()) {
        return {};
    }
    EXPECT_EQ(options.error().code, Error_code::invalid) << query;
    return options.error().field;
}

TEST(LoadOptionsTest, ParseEmptyJsonGivesDefaults) {
    auto options = parse_load_options<Cue>("{}");
    ASSERT_TRUE(options.has_value());
    EXPECT_FALSE(options->filter.has_value());
    EXPECT_TRUE(options->sort.empty());
    EXPECT_EQ(options->skip, 0);
    EXPECT_FALSE(options->take.has_value());
    EXPECT_FALSE(options->require_total_count);
}

TEST(LoadOptionsTest, ParseSimpleFilterBecomesOneCondition) {
    auto options = parse_load_options<Cue>(R"({"filter":["player","=",3]})");
    ASSERT_TRUE(options.has_value());
    ASSERT_TRUE(options->filter.has_value());
    const Filter& filter = options->filter.value();
    ASSERT_TRUE(filter.condition.has_value());
    const Condition& condition = filter.condition.value();
    EXPECT_EQ(condition.member, 1u);  // member `player`
    EXPECT_EQ(condition.op, Operator::equal);
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(condition.value));
    EXPECT_EQ(std::get<std::int64_t>(condition.value), 3);
}

TEST(LoadOptionsTest, ParseAndGroupOfTwoConditions) {
    auto options =
        parse_load_options<Cue>(R"({"filter":[["mass",">=",0.5],"and",["tip","=","nickel"]]})");
    ASSERT_TRUE(options.has_value());
    ASSERT_TRUE(options->filter.has_value());
    const Filter& filter = options->filter.value();
    EXPECT_FALSE(filter.condition.has_value());
    EXPECT_EQ(filter.junction, Junction::all_of);
    ASSERT_EQ(filter.children.size(), 2u);
    const std::optional<Condition>& first_condition = filter.children[0].condition;
    const std::optional<Condition>& second_condition = filter.children[1].condition;
    ASSERT_TRUE(first_condition.has_value());
    ASSERT_TRUE(second_condition.has_value());
    const Condition& first = first_condition.value();
    EXPECT_EQ(first.member, 3u);  // member `mass`
    EXPECT_EQ(first.op, Operator::greater_or_equal);
    ASSERT_TRUE(std::holds_alternative<double>(first.value));
    EXPECT_EQ(std::get<double>(first.value), 0.5);
    const Condition& second = second_condition.value();
    EXPECT_EQ(second.member, 5u);  // member `tip`
    EXPECT_EQ(second.op, Operator::equal);
    // An enum value is kept as its declared name.
    ASSERT_TRUE(std::holds_alternative<std::string>(second.value));
    EXPECT_EQ(std::get<std::string>(second.value), "nickel");
}

TEST(LoadOptionsTest, ParseNestedFilterKeepsNesting) {
    auto options = parse_load_options<Cue>(
        R"({"filter":[["mass","<",0.5],"or",[["tip","=","dime"],"and",["name","contains","gara"]]]})");
    ASSERT_TRUE(options.has_value());
    ASSERT_TRUE(options->filter.has_value());
    const Filter& filter = options->filter.value();
    ASSERT_EQ(filter.junction, Junction::any_of);
    ASSERT_EQ(filter.children.size(), 2u);
    const std::optional<Condition>& outer_condition = filter.children[0].condition;
    ASSERT_TRUE(outer_condition.has_value());
    const Condition& outer = outer_condition.value();
    EXPECT_EQ(outer.member, 3u);
    EXPECT_EQ(outer.op, Operator::less);
    const Filter& inner = filter.children[1];
    EXPECT_FALSE(inner.condition.has_value());
    EXPECT_EQ(inner.junction, Junction::all_of);
    ASSERT_EQ(inner.children.size(), 2u);
    const std::optional<Condition>& inner_first_condition = inner.children[0].condition;
    const std::optional<Condition>& inner_second_condition = inner.children[1].condition;
    ASSERT_TRUE(inner_first_condition.has_value());
    ASSERT_TRUE(inner_second_condition.has_value());
    const Condition& inner_first = inner_first_condition.value();
    EXPECT_EQ(inner_first.member, 5u);
    EXPECT_EQ(inner_first.op, Operator::equal);
    const Condition& inner_second = inner_second_condition.value();
    EXPECT_EQ(inner_second.member, 2u);  // member `name`
    EXPECT_EQ(inner_second.op, Operator::contains);
    EXPECT_EQ(std::get<std::string>(inner_second.value), "gara");
}

TEST(LoadOptionsTest, ParseNotGroupIsNegated) {
    auto options = parse_load_options<Cue>(R"({"filter":["!",["tip","=","dime"]]})");
    ASSERT_TRUE(options.has_value());
    ASSERT_TRUE(options->filter.has_value());
    const Filter& filter = options->filter.value();
    EXPECT_TRUE(filter.negated);
    ASSERT_EQ(filter.children.size(), 1u);
    const std::optional<Condition>& condition_option = filter.children[0].condition;
    ASSERT_TRUE(condition_option.has_value());
    const Condition& condition = condition_option.value();
    EXPECT_EQ(condition.member, 5u);
    EXPECT_EQ(condition.op, Operator::equal);
    EXPECT_EQ(std::get<std::string>(condition.value), "dime");
}

TEST(LoadOptionsTest, ParseSortKeysKeepOrderAndDefaultAscending) {
    auto options = parse_load_options<Cue>(
        R"({"sort":[{"selector":"mass","desc":true},{"selector":"name"}]})");
    ASSERT_TRUE(options.has_value());
    ASSERT_EQ(options->sort.size(), 2u);
    EXPECT_EQ(options->sort[0].member, 3u);
    EXPECT_TRUE(options->sort[0].descending);
    EXPECT_EQ(options->sort[1].member, 2u);
    EXPECT_FALSE(options->sort[1].descending);
}

TEST(LoadOptionsTest, ParseSkipTakeRequireTotalCount) {
    auto options = parse_load_options<Cue>(R"({"skip":10,"take":5,"requireTotalCount":true})");
    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->skip, 10);
    ASSERT_TRUE(options->take.has_value());
    EXPECT_EQ(options->take.value(), 5);
    EXPECT_TRUE(options->require_total_count);
}

TEST(LoadOptionsTest, UnknownFieldIsInvalid) {
    EXPECT_EQ(invalid_field(R"({"filter":["colour","=",1]})"), "colour");
}

TEST(LoadOptionsTest, UnknownOperatorIsInvalid) {
    EXPECT_EQ(invalid_field(R"({"filter":["mass","~",1]})"), "mass");
}

TEST(LoadOptionsTest, WrongTypedValueIsInvalid) {
    EXPECT_EQ(invalid_field(R"({"filter":["mass","=","heavy"]})"), "mass");
    EXPECT_EQ(invalid_field(R"({"filter":["tip","=","square"]})"), "tip");
    EXPECT_EQ(invalid_field(R"({"filter":["player","=",1.5]})"), "player");
}

TEST(LoadOptionsTest, BadShapeIsInvalid) {
    for (const auto* query : {"not json", R"({"skip":-1})", R"({"take":0})", R"({"take":-3})"}) {
        auto options = parse_load_options<Cue>(query);
        ASSERT_FALSE(options.has_value()) << query;
        EXPECT_EQ(options.error().code, Error_code::invalid) << query;
    }
}

TEST(LoadOptionsTest, TextOperatorsOnNonStringMemberAreInvalid) {
    EXPECT_EQ(invalid_field(R"({"filter":["mass","contains","0.5"]})"), "mass");
    EXPECT_EQ(invalid_field(R"({"filter":["player","startswith","1"]})"), "player");
    EXPECT_EQ(invalid_field(R"({"filter":["id","endswith","1"]})"), "id");
}

TEST(LoadOptionsTest, ValidateRejectsBadBuiltOptions) {
    const Condition out_of_range_condition{.member = 99, .op = Operator::equal, .value = std::int64_t{1}};
    const Load_options out_of_range{
        .filter = Filter{.children = {Filter{.condition = out_of_range_condition}}}};
    auto first = validate<Cue>(out_of_range);
    ASSERT_FALSE(first.has_value());
    EXPECT_EQ(first.error().code, Error_code::invalid);
    auto applied = zerox::core::apply<Cue>(make_rows(), out_of_range);
    ASSERT_FALSE(applied.has_value());
    EXPECT_EQ(applied.error().code, Error_code::invalid);

    // Member `mass` is a double, the value holds an integer.
    const Load_options wrong_alternative{
        .filter = Filter{.condition = Condition{.member = 3, .op = Operator::equal, .value = std::int64_t{1}}}};
    auto second = validate<Cue>(wrong_alternative);
    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error().code, Error_code::invalid);

    // Member `tip` is an enum kept as a declared name, the value holds an integer.
    const Load_options wrong_alternative_enum{
        .filter = Filter{.condition = Condition{.member = 5, .op = Operator::equal, .value = std::int64_t{1}}}};
    auto third = validate<Cue>(wrong_alternative_enum);
    ASSERT_FALSE(third.has_value());
    EXPECT_EQ(third.error().code, Error_code::invalid);
}

TEST(LoadOptionsTest, ApplyKeepsRowsTheFilterAccepts) {
    EXPECT_EQ(ids_for(R"({"filter":["name","=","Gara"]})"), (std::vector<std::int64_t>{1}));
    EXPECT_EQ(ids_for(R"({"filter":["tip","<>","nickel"]})"), (std::vector<std::int64_t>{1, 3, 5}));
    EXPECT_EQ(ids_for(R"({"filter":["mass","<",0.5]})"), (std::vector<std::int64_t>{4}));
    EXPECT_EQ(ids_for(R"({"filter":["mass","<=",0.5]})"), (std::vector<std::int64_t>{1, 4}));
    EXPECT_EQ(ids_for(R"({"filter":["mass",">",0.6]})"), (std::vector<std::int64_t>{3}));
    EXPECT_EQ(ids_for(R"({"filter":["mass",">=",0.6]})"), (std::vector<std::int64_t>{2, 3, 5}));
    EXPECT_EQ(ids_for(R"({"filter":["name","contains","ara"]})"), (std::vector<std::int64_t>{1, 3}));
    EXPECT_EQ(ids_for(R"({"filter":["name","startswith","Ga"]})"), (std::vector<std::int64_t>{1, 3}));
    EXPECT_EQ(ids_for(R"({"filter":["name","endswith","ong"]})"), (std::vector<std::int64_t>{3}));
}

TEST(LoadOptionsTest, ApplyCombinesWithAndOrNot) {
    EXPECT_EQ(ids_for(R"({"filter":[["mass",">=",0.5],"and",["tip","=","nickel"]]})"),
              (std::vector<std::int64_t>{2}));
    EXPECT_EQ(ids_for(R"({"filter":[["mass","<",0.46],"or",["tip","=","nickel"]]})"),
              (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(ids_for(R"({"filter":["!",["tip","=","dime"]]})"), (std::vector<std::int64_t>{2, 4}));
}

TEST(LoadOptionsTest, ApplySortsByIdAscendingWithoutKeys) {
    auto rows = make_rows();
    std::reverse(rows.begin(), rows.end());
    auto result = zerox::core::apply<Cue>(std::move(rows), Load_options{});
    ASSERT_TRUE(result.has_value());
    std::vector<std::int64_t> ids;
    for (const auto& cue : result->rows) {
        ids.push_back(cue.id.value);
    }
    EXPECT_EQ(ids, (std::vector<std::int64_t>{1, 2, 3, 4, 5}));
}

TEST(LoadOptionsTest, ApplySortsByFirstKeyThenNext) {
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"name"}]})"), (std::vector<std::int64_t>{5, 1, 3, 4, 2}));
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"mass","desc":true},{"selector":"name"}]})"),
              (std::vector<std::int64_t>{3, 5, 2, 1, 4}));
}

TEST(LoadOptionsTest, ApplyReversesOneKeyWithDesc) {
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"name","desc":true}]})"),
              (std::vector<std::int64_t>{2, 4, 3, 1, 5}));
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"mass"},{"selector":"name","desc":true}]})"),
              (std::vector<std::int64_t>{4, 1, 2, 5, 3}));
}

TEST(LoadOptionsTest, ApplySkipTakeAfterFilterAndSort) {
    auto options = parse_load_options<Cue>(
        R"({"sort":[{"selector":"name"}],"skip":1,"take":2,"requireTotalCount":true})");
    ASSERT_TRUE(options.has_value());
    auto result = zerox::core::apply<Cue>(make_rows(), options.value());
    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->rows.size(), 2u);
    EXPECT_EQ(result->rows[0].id, Id{1});
    EXPECT_EQ(result->rows[1].id, Id{3});
    ASSERT_TRUE(result->total.has_value());
    EXPECT_EQ(result->total.value(), 5);
}

TEST(LoadOptionsTest, TotalPresentOnlyWhenRequired) {
    auto without = parse_load_options<Cue>("{}");
    ASSERT_TRUE(without.has_value());
    auto result = zerox::core::apply<Cue>(make_rows(), without.value());
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->total.has_value());

    auto with_total = parse_load_options<Cue>(R"({"requireTotalCount":true,"take":2})");
    ASSERT_TRUE(with_total.has_value());
    auto counted = zerox::core::apply<Cue>(make_rows(), with_total.value());
    ASSERT_TRUE(counted.has_value());
    ASSERT_TRUE(counted->total.has_value());
    EXPECT_EQ(counted->total.value(), 5);
    EXPECT_EQ(counted->rows.size(), 2u);
}

// max_page_size + 5 rows with ids 1..max_page_size+5, to exercise the page limit.
std::vector<Cue> make_page_rows() {
    std::vector<Cue> rows;
    for (std::int64_t id = 1; id <= zerox::core::max_page_size + 5; ++id) {
        Cue cue = a_cue(Id{7});
        cue.id = Id{id};
        rows.push_back(cue);
    }
    return rows;
}

TEST(LoadOptionsTest, APageWithoutTakeHoldsAtMostMaxPageSizeRows) {
    auto result = zerox::core::apply<Cue>(make_page_rows(), Load_options{});
    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->rows.size(), static_cast<std::size_t>(zerox::core::max_page_size));
    EXPECT_EQ(result->rows.front().id, Id{1});
    EXPECT_EQ(result->rows.back().id, Id{zerox::core::max_page_size});
}

TEST(LoadOptionsTest, ATakeAboveTheMaximumIsInvalidNamingTake) {
    const Load_options options{.take = zerox::core::max_page_size + 1};
    auto result = validate<Cue>(options);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "take");
}

TEST(LoadOptionsTest, ATakeEqualToTheMaximumIsAccepted) {
    const Load_options options{.take = zerox::core::max_page_size};
    auto result = validate<Cue>(options);
    ASSERT_TRUE(result.has_value()) << result.error().detail;
}

TEST(LoadOptionsTest, PageOfIsTheTakeOrTheMaximum) {
    EXPECT_EQ(zerox::core::page_of(Load_options{}), zerox::core::max_page_size);
    EXPECT_EQ(zerox::core::page_of(Load_options{.take = 7}), 7);
}

TEST(LoadOptionsTest, TheTotalCountsEveryMatchingRowBeyondThePage) {
    const Load_options options{.require_total_count = true};
    auto result = zerox::core::apply<Cue>(make_page_rows(), options);
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->total.has_value());
    EXPECT_EQ(result->total.value(), zerox::core::max_page_size + 5);
    EXPECT_EQ(result->rows.size(), static_cast<std::size_t>(zerox::core::max_page_size));
}

TEST(LoadOptionsTest, EnumComparedByDeclaredName) {
    EXPECT_EQ(ids_for(R"({"filter":["tip","=","nickel"]})"), (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(ids_for(R"({"filter":["tip","<>","dime"]})"), (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"tip"}]})"), (std::vector<std::int64_t>{1, 3, 5, 2, 4}));
    EXPECT_EQ(ids_for(R"({"sort":[{"selector":"tip","desc":true}]})"),
              (std::vector<std::int64_t>{2, 4, 1, 3, 5}));
}

// Four sessions, ids 1-4, over one day: finished varies, started steps an hour per id, ended is
// empty on 2 and 4, score is empty on 2. The day's first instant is 2026-12-21T00:00:00Z.
std::vector<Session> make_session_rows() {
    constexpr std::int64_t day = 1797811200000000;
    constexpr std::int64_t hour = 3600000000;
    const auto at = [](std::int64_t micros) {
        return zerox::core::Utc_time{std::chrono::microseconds{micros}};
    };
    const auto row = [&](Id id, bool finished, std::int64_t started,
                         std::optional<zerox::core::Utc_time> ended, std::optional<double> score) {
        Session session = a_session(Id{7});
        session.id = id;
        session.finished = finished;
        session.started = at(started);
        session.ended = ended;
        session.score = score;
        return session;
    };
    return {row(Id{1}, true, day, at(day + hour), 0.3),
            row(Id{2}, false, day + hour, std::nullopt, std::nullopt),
            row(Id{3}, true, day + 2 * hour, at(day + 2 * hour), 0.7),
            row(Id{4}, false, day + 3 * hour, std::nullopt, 0.5)};
}

std::vector<std::int64_t> session_ids_for(std::string_view query) {
    auto options = parse_load_options<Session>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = zerox::core::apply<Session>(make_session_rows(), *options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    std::vector<std::int64_t> ids;
    for (const auto& session : result->rows) {
        ids.push_back(session.id.value);
    }
    return ids;
}

std::string session_invalid_field(std::string_view query) {
    auto options = parse_load_options<Session>(query);
    EXPECT_FALSE(options.has_value()) << query;
    if (options.has_value()) {
        return {};
    }
    EXPECT_EQ(options.error().code, Error_code::invalid) << query;
    return options.error().field;
}

Condition session_condition(std::string_view query) {
    auto options = parse_load_options<Session>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return Condition{};
    }
    EXPECT_TRUE(options->filter.has_value()) << query;
    if (!options->filter.has_value() || !options->filter->condition.has_value()) {
        return Condition{};
    }
    return options->filter->condition.value();
}

TEST(LoadOptionsTest, SessionConditionsHoldStoredForms) {
    const Condition finished = session_condition(R"({"filter":["finished","=",true]})");
    EXPECT_EQ(finished.member, 4u);
    EXPECT_EQ(finished.op, Operator::equal);
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(finished.value));
    EXPECT_EQ(std::get<std::int64_t>(finished.value), 1);

    const Condition shots = session_condition(R"({"filter":["shots",">=",3]})");
    EXPECT_EQ(shots.member, 3u);
    EXPECT_EQ(shots.op, Operator::greater_or_equal);
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(shots.value));
    EXPECT_EQ(std::get<std::int64_t>(shots.value), 3);

    const Condition started =
        session_condition(R"({"filter":["started","<","2026-12-21T00:00:00Z"]})");
    EXPECT_EQ(started.member, 5u);
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(started.value));
    EXPECT_EQ(std::get<std::int64_t>(started.value), 1797811200000000);
}

TEST(LoadOptionsTest, NullConditionsParseOnlyOnOptionalsWithEqualOperators) {
    const Condition is_null = session_condition(R"({"filter":["ended","=",null]})");
    EXPECT_EQ(is_null.member, 6u);
    EXPECT_EQ(is_null.op, Operator::equal);
    EXPECT_TRUE(std::holds_alternative<std::monostate>(is_null.value));

    const Condition not_null = session_condition(R"({"filter":["ended","<>",null]})");
    EXPECT_EQ(not_null.member, 6u);
    EXPECT_EQ(not_null.op, Operator::not_equal);
    EXPECT_TRUE(std::holds_alternative<std::monostate>(not_null.value));

    EXPECT_EQ(session_invalid_field(R"({"filter":["ended","<",null]})"), "ended");
    EXPECT_EQ(session_invalid_field(R"({"filter":["shots","=",null]})"), "shots");
}

TEST(LoadOptionsTest, TextOperatorParsesOnOptionalStringNotOnInteger) {
    const Condition note = session_condition(R"({"filter":["note","contains","x"]})");
    EXPECT_EQ(note.member, 8u);
    EXPECT_EQ(note.op, Operator::contains);
    EXPECT_EQ(session_invalid_field(R"({"filter":["shots","contains","x"]})"), "shots");
}

TEST(LoadOptionsTest, ApplySessionNullsAndEmptyOptionals) {
    EXPECT_EQ(session_ids_for(R"({"filter":["ended","=",null]})"), (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(session_ids_for(R"({"filter":["ended","<>",null]})"), (std::vector<std::int64_t>{1, 3}));
    // An empty score is in none of the comparisons.
    EXPECT_EQ(session_ids_for(R"({"filter":["score",">",0.5]})"), (std::vector<std::int64_t>{3}));
    EXPECT_EQ(session_ids_for(R"({"filter":["score","<=",0.5]})"), (std::vector<std::int64_t>{1, 4}));
    EXPECT_EQ(session_ids_for(R"({"filter":["score","<>",0.5]})"), (std::vector<std::int64_t>{1, 3}));
}

TEST(LoadOptionsTest, ApplySessionSortsEndedWithNullsFirstAndLast) {
    EXPECT_EQ(session_ids_for(R"({"sort":[{"selector":"ended"}]})"),
              (std::vector<std::int64_t>{2, 4, 1, 3}));
    EXPECT_EQ(session_ids_for(R"({"sort":[{"selector":"ended","desc":true}]})"),
              (std::vector<std::int64_t>{3, 1, 2, 4}));
}

TEST(LoadOptionsTest, ApplySessionFiltersAndSortsBooleansAndInstants) {
    EXPECT_EQ(session_ids_for(R"({"filter":["finished","=",true]})"), (std::vector<std::int64_t>{1, 3}));
    EXPECT_EQ(session_ids_for(R"({"filter":["finished","=",false]})"), (std::vector<std::int64_t>{2, 4}));
    EXPECT_EQ(session_ids_for(R"({"sort":[{"selector":"started"}]})"),
              (std::vector<std::int64_t>{1, 2, 3, 4}));
    EXPECT_EQ(session_ids_for(R"({"sort":[{"selector":"started","desc":true}]})"),
              (std::vector<std::int64_t>{4, 3, 2, 1}));
    EXPECT_EQ(session_ids_for(R"({"sort":[{"selector":"finished"}]})"),
              (std::vector<std::int64_t>{2, 4, 1, 3}));
}

std::vector<std::int64_t> recording_ids_for(std::string_view query) {
    auto options = parse_load_options<Recording>(query);
    EXPECT_TRUE(options.has_value()) << query;
    if (!options.has_value()) {
        return {};
    }
    auto result = zerox::core::apply<Recording>(recordings_for_queries(), *options);
    EXPECT_TRUE(result.has_value()) << query;
    if (!result.has_value()) {
        return {};
    }
    std::vector<std::int64_t> ids;
    for (const auto& recording : result->rows) {
        ids.push_back(recording.id.value);
    }
    return ids;
}

TEST(LoadOptionsTest, ABlobConditionReadsHexAndApplyFindsTheRow) {
    EXPECT_EQ(recording_ids_for(R"({"filter":["data","=","00FF"]})"), (std::vector<std::int64_t>{3}));
}

TEST(LoadOptionsTest, ATextOperatorOnABlobMemberIsInvalid) {
    auto options = parse_load_options<Recording>(R"({"filter":["data","contains","00"]})");
    ASSERT_FALSE(options.has_value());
    EXPECT_EQ(options.error().code, Error_code::invalid);
    EXPECT_EQ(options.error().field, "data");
}

TEST(LoadOptionsTest, SortingByABlobFollowsSqlitesOrder) {
    EXPECT_EQ(recording_ids_for(R"({"sort":[{"selector":"data"}]})"),
              (std::vector<std::int64_t>{3, 4, 2, 1}));
}

}  // namespace