#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include <nlohmann/json.hpp>

#include <zerox/core/error.hpp>
#include <zerox/core/field_type.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/utc_time.hpp>
#include <zerox/testing/sample_records.hpp>

namespace {

using zerox::core::Bytes;
using zerox::core::compare_stored;
using zerox::core::Described;
using zerox::core::Error_code;
using zerox::core::Field_member;
using zerox::core::Field_type;
using zerox::core::from_text;
using zerox::core::Id;
using zerox::core::Operator;
using zerox::core::order_stored;
using zerox::core::Storage;
using zerox::core::Utc_time;
using zerox::core::Value;
using zerox::testing::Recording;
using zerox::testing::Session;
using zerox::testing::Tip_shape;

static_assert(Field_member<Id>);
static_assert(Field_member<std::int64_t>);
static_assert(Field_member<bool>);
static_assert(Field_member<double>);
static_assert(Field_member<std::string>);
static_assert(Field_member<Tip_shape>);
static_assert(Field_member<Utc_time>);
static_assert(Field_member<std::optional<Id>>);
static_assert(!Field_member<float>);

static_assert(Described<Session>);

// A member of an unsupported type does not make its record described.
struct HasFloat {
    Id id;
    float mass{};
};
static_assert(!Described<HasFloat>);

// stored -> from_stored for one member; the field name only names the error.
template <class M>
M round_trip(const M& member) {
    auto back = Field_type<M>::from_stored("member", Field_type<M>::stored(member));
    EXPECT_TRUE(back.has_value());
    return back.value_or(M{});
}

TEST(FieldTypeTest, TheStorageOfEachType) {
    EXPECT_EQ(Field_type<Id>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::int64_t>::storage, Storage::integer);
    EXPECT_EQ(Field_type<bool>::storage, Storage::integer);
    EXPECT_EQ(Field_type<Utc_time>::storage, Storage::integer);
    EXPECT_EQ(Field_type<double>::storage, Storage::real);
    EXPECT_EQ(Field_type<std::string>::storage, Storage::text);
    EXPECT_EQ(Field_type<Tip_shape>::storage, Storage::text);
    EXPECT_EQ(Field_type<std::optional<Id>>::storage, Field_type<Id>::storage);
    EXPECT_EQ(Field_type<std::optional<std::int64_t>>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::optional<bool>>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::optional<Utc_time>>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::optional<double>>::storage, Storage::real);
    EXPECT_EQ(Field_type<std::optional<std::string>>::storage, Storage::text);
}

TEST(FieldTypeTest, OnlyAnOptionalMemberIsNullable) {
    EXPECT_TRUE(Field_type<std::optional<std::int64_t>>::nullable);
    EXPECT_TRUE(Field_type<std::optional<Utc_time>>::nullable);
    EXPECT_TRUE(Field_type<std::optional<std::string>>::nullable);
    EXPECT_TRUE(Field_type<std::optional<double>>::nullable);
    EXPECT_TRUE(Field_type<std::optional<Tip_shape>>::nullable);
    EXPECT_FALSE(Field_type<Id>::nullable);
    EXPECT_FALSE(Field_type<std::int64_t>::nullable);
    EXPECT_FALSE(Field_type<bool>::nullable);
    EXPECT_FALSE(Field_type<Utc_time>::nullable);
    EXPECT_FALSE(Field_type<double>::nullable);
    EXPECT_FALSE(Field_type<std::string>::nullable);
    EXPECT_FALSE(Field_type<Tip_shape>::nullable);
}

TEST(FieldTypeTest, StoredIsTheSqliteFormOfEachType) {
    EXPECT_EQ(Field_type<Id>::stored(Id{7}), Value{std::int64_t{7}});
    EXPECT_EQ(Field_type<std::int64_t>::stored(std::int64_t{-5}), Value{std::int64_t{-5}});
    EXPECT_EQ(Field_type<bool>::stored(true), Value{std::int64_t{1}});
    EXPECT_EQ(Field_type<bool>::stored(false), Value{std::int64_t{0}});
    EXPECT_EQ(Field_type<double>::stored(0.25), Value{0.25});
    EXPECT_EQ(Field_type<std::string>::stored("x"), Value{std::string{"x"}});
    EXPECT_EQ(Field_type<Tip_shape>::stored(Tip_shape::dime), Value{std::string{"dime"}});
    const Utc_time instant{std::chrono::microseconds{1797849000123456}};
    EXPECT_EQ(Field_type<Utc_time>::stored(instant), Value{std::int64_t{1797849000123456}});
    EXPECT_EQ(Field_type<std::optional<Id>>::stored(Id{7}), Value{std::int64_t{7}});
}

TEST(FieldTypeTest, FromStoredReadsEachTypeBack) {
    EXPECT_EQ(round_trip(Id{7}), Id{7});
    EXPECT_EQ(round_trip(std::int64_t{-5}), std::int64_t{-5});
    EXPECT_EQ(round_trip(true), true);
    EXPECT_EQ(round_trip(false), false);
    EXPECT_EQ(round_trip(0.25), 0.25);
    EXPECT_EQ(round_trip(std::string{"x"}), std::string{"x"});
    EXPECT_EQ(round_trip(Tip_shape::dime), Tip_shape::dime);
    const Utc_time instant{std::chrono::microseconds{1797849000123456}};
    EXPECT_EQ(round_trip(instant), instant);
    EXPECT_EQ(round_trip(std::optional<Id>{Id{7}}), std::optional<Id>{Id{7}});
}

TEST(FieldTypeTest, AnEmptyOptionalStoresMonostateAndReadsBackAsNullopt) {
    EXPECT_EQ(Field_type<std::optional<Id>>::stored(std::nullopt), Value{std::monostate{}});
    auto read = Field_type<std::optional<Id>>::from_stored("cue", Value{std::monostate{}});
    ASSERT_TRUE(read.has_value());
    EXPECT_FALSE(read->has_value());
}

TEST(FieldTypeTest, FromStoredRefusesWithInvalidNamingTheField) {
    auto bool_as_two = Field_type<bool>::from_stored("finished", Value{std::int64_t{2}});
    ASSERT_FALSE(bool_as_two.has_value());
    EXPECT_EQ(bool_as_two.error().code, Error_code::invalid);
    EXPECT_EQ(bool_as_two.error().field, "finished");

    auto enum_huge = Field_type<Tip_shape>::from_stored("tip", Value{std::string{"huge"}});
    ASSERT_FALSE(enum_huge.has_value());
    EXPECT_EQ(enum_huge.error().code, Error_code::invalid);
    EXPECT_EQ(enum_huge.error().field, "tip");

    auto monostate_for_int = Field_type<std::int64_t>::from_stored("shots", Value{std::monostate{}});
    ASSERT_FALSE(monostate_for_int.has_value());
    EXPECT_EQ(monostate_for_int.error().code, Error_code::invalid);
    EXPECT_EQ(monostate_for_int.error().field, "shots");
}

TEST(FieldTypeTest, FromJsonReadsEachTypesJsonForm) {
    auto id = Field_type<Id>::from_json("id", nlohmann::json(7));
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(*id, Value{std::int64_t{7}});

    auto fractional = Field_type<std::int64_t>::from_json("shots", nlohmann::json(1.5));
    ASSERT_FALSE(fractional.has_value());
    EXPECT_EQ(fractional.error().code, Error_code::invalid);
    EXPECT_EQ(fractional.error().field, "shots");
    EXPECT_EQ(fractional.error().detail, "expected an integer");

    auto truth = Field_type<bool>::from_json("finished", nlohmann::json(true));
    ASSERT_TRUE(truth.has_value());
    EXPECT_EQ(*truth, Value{std::int64_t{1}});
    auto words = Field_type<bool>::from_json("finished", nlohmann::json("yes"));
    ASSERT_FALSE(words.has_value());
    EXPECT_EQ(words.error().code, Error_code::invalid);

    auto score = Field_type<double>::from_json("score", nlohmann::json(0.5));
    ASSERT_TRUE(score.has_value());
    EXPECT_EQ(*score, Value{0.5});

    auto tip = Field_type<Tip_shape>::from_json("tip", nlohmann::json("dime"));
    ASSERT_TRUE(tip.has_value());
    EXPECT_EQ(*tip, Value{std::string{"dime"}});

    auto optional_null = Field_type<std::optional<Id>>::from_json("cue", nlohmann::json(nullptr));
    ASSERT_TRUE(optional_null.has_value());
    EXPECT_EQ(*optional_null, Value{std::monostate{}});

    auto non_optional_null = Field_type<Id>::from_json("id", nlohmann::json(nullptr));
    ASSERT_FALSE(non_optional_null.has_value());
    EXPECT_EQ(non_optional_null.error().code, Error_code::invalid);
}

TEST(FieldTypeTest, FromJsonOfUtcTimeReadsIso8601Utc) {
    auto plain = Field_type<Utc_time>::from_json("started", nlohmann::json("2026-12-21T10:30:00Z"));
    ASSERT_TRUE(plain.has_value());
    EXPECT_EQ(*plain, Value{std::int64_t{1797849000000000}});

    auto micros = Field_type<Utc_time>::from_json("started", nlohmann::json("2026-12-21T10:30:00.123456Z"));
    ASSERT_TRUE(micros.has_value());
    EXPECT_EQ(*micros, Value{std::int64_t{1797849000123456}});

    for (const std::string bad : {"2026-12-21 10:30:00", "2026-12-21T10:30:00+01:00"}) {
        auto parsed = Field_type<Utc_time>::from_json("started", nlohmann::json(bad));
        ASSERT_FALSE(parsed.has_value());
        EXPECT_EQ(parsed.error().code, Error_code::invalid);
        EXPECT_EQ(parsed.error().field, "started");
        EXPECT_EQ(parsed.error().detail, "expected an ISO 8601 UTC time");
    }

    auto number = Field_type<Utc_time>::from_json("started", nlohmann::json(42));
    ASSERT_FALSE(number.has_value());
    EXPECT_EQ(number.error().code, Error_code::invalid);
    EXPECT_EQ(number.error().detail, "expected an ISO 8601 UTC time");
}

TEST(FieldTypeTest, FromTextReadsEachTypesTextForm) {
    EXPECT_EQ(from_text<Id>("id", "7"), Value{std::int64_t{7}});
    EXPECT_EQ(from_text<std::int64_t>("shots", "-5"), Value{std::int64_t{-5}});
    EXPECT_EQ(from_text<bool>("finished", "true"), Value{std::int64_t{1}});
    EXPECT_EQ(from_text<bool>("finished", "false"), Value{std::int64_t{0}});
    EXPECT_EQ(from_text<double>("score", "0.25"), Value{0.25});
    EXPECT_EQ(from_text<std::string>("name", "a b"), Value{std::string{"a b"}});
    EXPECT_EQ(from_text<std::string>("name", "42"), Value{std::string{"42"}});
    EXPECT_EQ(from_text<Tip_shape>("tip", "dime"), Value{std::string{"dime"}});
    EXPECT_EQ(from_text<Utc_time>("started", "2026-12-21T10:30:00Z"),
              Value{std::int64_t{1797849000000000}});
}

TEST(FieldTypeTest, FromTextOfAnOptionalNumberReadsNullAsEmptyAndOfAnOptionalTextAsTheWord) {
    EXPECT_EQ(from_text<std::optional<std::int64_t>>("shots", "null"), Value{std::monostate{}});
    EXPECT_EQ(from_text<std::optional<std::int64_t>>("shots", "3"), Value{std::int64_t{3}});
    EXPECT_EQ(from_text<std::optional<std::string>>("name", "null"), Value{std::string{"null"}});
}

TEST(FieldTypeTest, FromTextRefusesWithInvalidNamingTheField) {
    for (const std::string text : {"1.5", "abc"}) {
        auto read = from_text<std::int64_t>("shots", text);
        ASSERT_FALSE(read.has_value());
        EXPECT_EQ(read.error().code, Error_code::invalid);
        EXPECT_EQ(read.error().field, "shots");
    }
    auto truth = from_text<bool>("finished", "yes");
    ASSERT_FALSE(truth.has_value());
    EXPECT_EQ(truth.error().code, Error_code::invalid);
    EXPECT_EQ(truth.error().field, "finished");

    auto empty = from_text<double>("score", "");
    ASSERT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().code, Error_code::invalid);
    EXPECT_EQ(empty.error().field, "score");

    auto huge = from_text<Tip_shape>("tip", "huge");
    ASSERT_FALSE(huge.has_value());
    EXPECT_EQ(huge.error().code, Error_code::invalid);
    EXPECT_EQ(huge.error().field, "tip");

    auto yesterday = from_text<Utc_time>("started", "yesterday");
    ASSERT_FALSE(yesterday.has_value());
    EXPECT_EQ(yesterday.error().code, Error_code::invalid);
    EXPECT_EQ(yesterday.error().field, "started");
}

static_assert(Field_member<std::chrono::milliseconds>);
static_assert(Field_member<std::chrono::seconds>);
static_assert(Field_member<std::chrono::duration<double>>);

TEST(FieldTypeTest, DurationStorageFollowsItsRep) {
    EXPECT_EQ(Field_type<std::chrono::milliseconds>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::chrono::seconds>::storage, Storage::integer);
    EXPECT_EQ(Field_type<std::chrono::duration<double>>::storage, Storage::real);
    EXPECT_FALSE(Field_type<std::chrono::milliseconds>::nullable);
    EXPECT_FALSE(Field_type<std::chrono::seconds>::nullable);
    EXPECT_FALSE(Field_type<std::chrono::duration<double>>::nullable);
    EXPECT_TRUE(Field_type<std::optional<std::chrono::milliseconds>>::nullable);
}

TEST(FieldTypeTest, DurationStoresItsCountInItsOwnUnit) {
    const std::chrono::milliseconds millis{1500};
    const std::chrono::seconds secs{3};
    const std::chrono::duration<double> quarter{0.25};
    EXPECT_EQ(Field_type<std::chrono::milliseconds>::stored(millis), Value{std::int64_t{1500}});
    EXPECT_EQ(Field_type<std::chrono::seconds>::stored(secs), Value{std::int64_t{3}});
    EXPECT_EQ(Field_type<std::chrono::duration<double>>::stored(quarter), Value{0.25});
    EXPECT_EQ(round_trip(millis), millis);
    EXPECT_EQ(round_trip(secs), secs);
    EXPECT_EQ(round_trip(quarter), quarter);
}

TEST(FieldTypeTest, DurationFromJsonAndFromText) {
    auto count = Field_type<std::chrono::milliseconds>::from_json("timeout", nlohmann::json(1500));
    ASSERT_TRUE(count.has_value());
    EXPECT_EQ(*count, Value{std::int64_t{1500}});

    auto fractional = Field_type<std::chrono::milliseconds>::from_json("timeout", nlohmann::json(1.5));
    ASSERT_FALSE(fractional.has_value());
    EXPECT_EQ(fractional.error().code, Error_code::invalid);
    EXPECT_EQ(fractional.error().field, "timeout");
    EXPECT_EQ(fractional.error().detail, "expected an integer");

    auto real = Field_type<std::chrono::duration<double>>::from_json("timeout", nlohmann::json(1.5));
    ASSERT_TRUE(real.has_value());
    EXPECT_EQ(*real, Value{1.5});

    auto text_for_count = Field_type<std::chrono::milliseconds>::from_json("timeout", nlohmann::json("1500"));
    ASSERT_FALSE(text_for_count.has_value());
    EXPECT_EQ(text_for_count.error().code, Error_code::invalid);

    auto from_text_count = from_text<std::chrono::milliseconds>("timeout", "1500");
    ASSERT_TRUE(from_text_count.has_value());
    EXPECT_EQ(*from_text_count, Value{std::int64_t{1500}});

    auto from_text_fraction = from_text<std::chrono::milliseconds>("timeout", "1.5");
    ASSERT_FALSE(from_text_fraction.has_value());
    EXPECT_EQ(from_text_fraction.error().code, Error_code::invalid);
    EXPECT_EQ(from_text_fraction.error().field, "timeout");
}

TEST(FieldTypeTest, DurationFromStoredRefusesTheWrongClass) {
    auto as_text = Field_type<std::chrono::milliseconds>::from_stored("timeout", Value{std::string{"1500"}});
    ASSERT_FALSE(as_text.has_value());
    EXPECT_EQ(as_text.error().code, Error_code::invalid);
    EXPECT_EQ(as_text.error().field, "timeout");

    auto as_int_for_real =
        Field_type<std::chrono::duration<double>>::from_stored("timeout", Value{std::int64_t{1}});
    ASSERT_FALSE(as_int_for_real.has_value());
    EXPECT_EQ(as_int_for_real.error().code, Error_code::invalid);
    EXPECT_EQ(as_int_for_real.error().field, "timeout");
}

static_assert(Field_type<std::string>::json_is_string);
static_assert(Field_type<Tip_shape>::json_is_string);
static_assert(Field_type<Utc_time>::json_is_string);
static_assert(Field_type<std::optional<std::string>>::json_is_string);
static_assert(!Field_type<Id>::json_is_string);
static_assert(!Field_type<std::int64_t>::json_is_string);
static_assert(!Field_type<bool>::json_is_string);
static_assert(!Field_type<double>::json_is_string);
static_assert(!Field_type<std::optional<double>>::json_is_string);

TEST(FieldTypeTest, JsonIsStringIsTrueForTheTypesWhoseJsonFormIsAString) {
    EXPECT_TRUE(Field_type<std::string>::json_is_string);
    EXPECT_TRUE(Field_type<Tip_shape>::json_is_string);
    EXPECT_TRUE(Field_type<Utc_time>::json_is_string);
    EXPECT_TRUE(Field_type<std::optional<std::string>>::json_is_string);
    EXPECT_FALSE(Field_type<Id>::json_is_string);
    EXPECT_FALSE(Field_type<std::int64_t>::json_is_string);
    EXPECT_FALSE(Field_type<bool>::json_is_string);
    EXPECT_FALSE(Field_type<double>::json_is_string);
    EXPECT_FALSE(Field_type<std::optional<double>>::json_is_string);
}

TEST(FieldTypeTest, CompareStoredFollowsSqlite) {
    const Value seven{std::int64_t{7}};
    const Value null_value{std::monostate{}};

    EXPECT_TRUE(compare_stored(seven, Operator::equal, Value{std::int64_t{7}}));
    EXPECT_TRUE(compare_stored(Value{std::int64_t{3}}, Operator::less, seven));
    EXPECT_FALSE(compare_stored(seven, Operator::not_equal, seven));
    EXPECT_TRUE(compare_stored(Value{2.5}, Operator::greater, Value{std::int64_t{2}}));
    EXPECT_TRUE(compare_stored(Value{std::string{"apple"}}, Operator::less, Value{std::string{"banana"}}));

    // A NULL column compared with a value is false for every operator; a value against a NULL
    // condition is false too, except not_equal, which means IS NOT NULL (below).
    for (const Operator op :
         {Operator::equal, Operator::not_equal, Operator::less, Operator::greater}) {
        EXPECT_FALSE(compare_stored(null_value, op, seven));
    }
    for (const Operator op : {Operator::equal, Operator::less, Operator::greater}) {
        EXPECT_FALSE(compare_stored(seven, op, null_value));
    }

    EXPECT_TRUE(compare_stored(null_value, Operator::equal, null_value));
    EXPECT_FALSE(compare_stored(null_value, Operator::not_equal, null_value));
    EXPECT_TRUE(compare_stored(seven, Operator::not_equal, null_value));
    EXPECT_FALSE(compare_stored(seven, Operator::equal, null_value));
}

static_assert(Field_member<Bytes>);
static_assert(Described<Recording>);

TEST(FieldTypeTest, BytesStorageIsBlob) {
    EXPECT_EQ(Field_type<Bytes>::storage, Storage::blob);
    EXPECT_FALSE(Field_type<Bytes>::nullable);
    EXPECT_TRUE(Field_type<Bytes>::json_is_string);
    EXPECT_TRUE(Field_type<std::optional<Bytes>>::nullable);
}

TEST(FieldTypeTest, BytesStoreAsThemselvesAndReadBack) {
    const Bytes blob{std::byte{0x00}, std::byte{0xFF}};
    EXPECT_EQ(Field_type<Bytes>::stored(blob), Value{blob});
    EXPECT_EQ(round_trip(blob), blob);
    const Bytes empty{};
    EXPECT_EQ(Field_type<Bytes>::stored(empty), Value{empty});
    auto read = Field_type<Bytes>::from_stored("data", Value{empty});
    ASSERT_TRUE(read.has_value());
    EXPECT_TRUE(read->empty());
}

TEST(FieldTypeTest, BytesFromStoredRefusesAText) {
    auto as_text = Field_type<Bytes>::from_stored("data", Value{std::string{"00FF"}});
    ASSERT_FALSE(as_text.has_value());
    EXPECT_EQ(as_text.error().code, Error_code::invalid);
    EXPECT_EQ(as_text.error().field, "data");
}

TEST(FieldTypeTest, BytesFromJsonAndFromTextReadHexDigits) {
    for (const std::string hex : {"00ff", "00FF"}) {
        auto read = Field_type<Bytes>::from_json("data", nlohmann::json(hex));
        ASSERT_TRUE(read.has_value());
        EXPECT_EQ(*read, (Value{Bytes{std::byte{0x00}, std::byte{0xFF}}}));
    }
    auto empty = Field_type<Bytes>::from_json("data", nlohmann::json(""));
    ASSERT_TRUE(empty.has_value());
    EXPECT_EQ(*empty, Value{Bytes{}});

    for (const std::string bad : {"0", "zz", "0x00"}) {
        auto read = Field_type<Bytes>::from_json("data", nlohmann::json(bad));
        ASSERT_FALSE(read.has_value());
        EXPECT_EQ(read.error().code, Error_code::invalid);
        EXPECT_EQ(read.error().field, "data");
        EXPECT_EQ(read.error().detail, "expected hex digits");
    }
    auto number = Field_type<Bytes>::from_json("data", nlohmann::json(42));
    ASSERT_FALSE(number.has_value());
    EXPECT_EQ(number.error().code, Error_code::invalid);
    EXPECT_EQ(number.error().field, "data");
    EXPECT_EQ(number.error().detail, "expected hex digits");

    auto from_text_read = from_text<Bytes>("data", "0A");
    ASSERT_TRUE(from_text_read.has_value());
    EXPECT_EQ(*from_text_read, Value{Bytes{std::byte{0x0A}}});
}

TEST(FieldTypeTest, OrderStoredPutsBlobsAfterTextAndComparesThemByteByByte) {
    const Value text{std::string{"zz"}};
    const Value zero_bytes{Bytes{std::byte{0x00}}};
    EXPECT_TRUE(order_stored(text, zero_bytes) < 0);

    const Value one{Bytes{std::byte{0x01}}};
    const Value one_zero{Bytes{std::byte{0x01}, std::byte{0x00}}};
    const Value two{Bytes{std::byte{0x02}}};
    EXPECT_TRUE(order_stored(one, one_zero) < 0);
    EXPECT_TRUE(order_stored(one_zero, two) < 0);

    const Value high{Bytes{std::byte{0x80}}};
    const Value low{Bytes{std::byte{0x7F}}};
    EXPECT_TRUE(order_stored(high, low) > 0);

    EXPECT_EQ(order_stored(one, one), 0);
}

TEST(FieldTypeTest, CompareStoredOnBlobs) {
    const Value one{Bytes{std::byte{0x01}}};
    const Value two{Bytes{std::byte{0x02}}};
    EXPECT_TRUE(compare_stored(one, Operator::equal, one));
    EXPECT_TRUE(compare_stored(one, Operator::not_equal, two));
    EXPECT_TRUE(compare_stored(one, Operator::less, two));

    const Value null_value{std::monostate{}};
    EXPECT_FALSE(compare_stored(null_value, Operator::equal, one));
    EXPECT_FALSE(compare_stored(null_value, Operator::not_equal, one));
    EXPECT_FALSE(compare_stored(one, Operator::contains, one));
}

}  // namespace