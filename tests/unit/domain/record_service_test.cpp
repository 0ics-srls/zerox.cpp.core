#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include <zerox/core/changes.hpp>
#include <zerox/testing/sample_records.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/rule.hpp>
#include <zerox/domain/change_hub.hpp>
#include <zerox/domain/record_service.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/fakes.hpp>

namespace {

using zerox::core::Change;
using zerox::testing::Cue;
using zerox::core::Describe;
using zerox::core::Error;
using zerox::core::Error_code;
using zerox::core::Id;
using zerox::core::IRule;
using zerox::core::Load_options;
using zerox::domain::Change_hub;
using zerox::domain::Record_service;
using zerox::testing::a_cue;
using zerox::testing::Memory_repository;
using zerox::testing::Memory_transactions;

// A rule that counts its calls, records the transaction depth it saw at each check, and refuses
// what the test tells it to refuse.
class Counting_rule : public IRule<Cue> {
public:
    explicit Counting_rule(std::shared_ptr<Memory_transactions> transactions)
        : m_transactions(std::move(transactions)) {}

    [[nodiscard]] std::expected<void, Error> check(const Cue&) override {
        ++m_calls;
        m_depths.push_back(m_transactions->depth());
        if (m_refuse) {
            return std::unexpected(Error{Error_code::conflict, "player", "the rule refuses"});
        }
        return {};
    }
    [[nodiscard]] int calls() const { return m_calls; }
    [[nodiscard]] const std::vector<int>& depths() const { return m_depths; }
    void refuse() { m_refuse = true; }

private:
    std::shared_ptr<Memory_transactions> m_transactions;
    int m_calls{};
    bool m_refuse{};
    std::vector<int> m_depths{};
};

// A service on the fakes and the real Change_hub, so a test can subscribe and see what is published.
struct Fixture {
    std::shared_ptr<Memory_repository<Cue>> rows = std::make_shared<Memory_repository<Cue>>();
    std::shared_ptr<Memory_transactions> transactions = std::make_shared<Memory_transactions>();
    std::shared_ptr<Change_hub> changes = std::make_shared<Change_hub>();
    std::shared_ptr<Counting_rule> rule;
    std::shared_ptr<Record_service<Cue>> service;

    Fixture() : rule(std::make_shared<Counting_rule>(transactions)) {
        service = std::make_shared<Record_service<Cue>>(rows, transactions, changes, rule);
    }
};

TEST(RecordServiceTest, SaveNewValidCueStoresCommitsOnceAndPublishes) {
    Fixture fixture;
    Change received{};
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change& change) {
        received = change;
        ++published;
    });

    const Cue cue = a_cue(Id{});
    const auto result = fixture.service->save(cue);
    ASSERT_TRUE(result.has_value());
    const Id new_id = *result;
    EXPECT_NE(new_id.value, 0);

    const auto stored = fixture.rows->load(new_id);
    ASSERT_TRUE(stored.has_value());
    ASSERT_TRUE(stored->has_value());
    EXPECT_EQ((*stored)->name, cue.name);

    EXPECT_EQ(fixture.transactions->runs(), 1);
    EXPECT_EQ(published, 1);
    EXPECT_EQ(received.table, Describe<Cue>::table);
    EXPECT_EQ(received.id.value, new_id.value);
}

TEST(RecordServiceTest, SaveOutOfRangeCueReturnsInvalidStoresNothingRunsNothingPublishesNothing) {
    Fixture fixture;
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change&) { ++published; });

    Cue cue = a_cue(Id{});
    cue.mass = 0.71;
    const auto result = fixture.service->save(cue);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "mass");

    const auto all = fixture.rows->load(Load_options{});
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->rows.size(), 0u);
    EXPECT_EQ(fixture.transactions->runs(), 0);
    EXPECT_EQ(published, 0);
}

TEST(RecordServiceTest, SaveWhenRepositoryFailsReturnsItsErrorPublishesNothing) {
    Fixture fixture;
    fixture.rows->set_failure(Error{Error_code::storage, "mass", "db down"});
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change&) { ++published; });

    const auto result = fixture.service->save(a_cue(Id{}));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::storage);
    EXPECT_EQ(published, 0);
}

TEST(RecordServiceTest, LoadByIdOfAnUnknownIdReturnsEmptyOptionalNotAnError) {
    Fixture fixture;
    const auto result = fixture.service->load(Id{999});
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->has_value());
}

TEST(RecordServiceTest, LoadWithAnEmptyQueryReturnsEveryStoredRow) {
    Fixture fixture;
    ASSERT_TRUE(fixture.service->save(a_cue(Id{})).has_value());
    ASSERT_TRUE(fixture.service->save(a_cue(Id{})).has_value());

    const auto result = fixture.service->load(Load_options{});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->rows.size(), 2u);
}

TEST(RecordServiceTest, RemoveStoredIdDeletesItAndPublishes) {
    Fixture fixture;
    const auto saved = fixture.service->save(a_cue(Id{}));
    ASSERT_TRUE(saved.has_value());
    const Id id = *saved;

    Change received{};
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change& change) {
        received = change;
        ++published;
    });

    const auto result = fixture.service->remove(id);
    ASSERT_TRUE(result.has_value());

    const auto gone = fixture.rows->load(id);
    ASSERT_TRUE(gone.has_value());
    EXPECT_FALSE(gone->has_value());
    EXPECT_EQ(published, 1);
    EXPECT_EQ(received.table, Describe<Cue>::table);
    EXPECT_EQ(received.id.value, id.value);
}

TEST(RecordServiceTest, RemoveUnknownIdReturnsNotFound) {
    Fixture fixture;
    const auto result = fixture.service->remove(Id{999});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::not_found);
}

TEST(RecordServiceTest, LoadByIdAndByQueryReturnWhatTheRepositoryReturns) {
    Fixture fixture;
    const auto saved = fixture.service->save(a_cue(Id{7}));
    ASSERT_TRUE(saved.has_value());
    const Id id = *saved;

    const auto by_id = fixture.service->load(id);
    ASSERT_TRUE(by_id.has_value());
    const auto repository_by_id = fixture.rows->load(id);
    ASSERT_TRUE(repository_by_id.has_value());
    ASSERT_TRUE(by_id->has_value());
    ASSERT_TRUE(repository_by_id->has_value());
    EXPECT_EQ(by_id->value().id, repository_by_id->value().id);
    EXPECT_EQ(by_id->value().name, repository_by_id->value().name);

    const auto by_query = fixture.service->load(Load_options{});
    ASSERT_TRUE(by_query.has_value());
    const auto repository_by_query = fixture.rows->load(Load_options{});
    ASSERT_TRUE(repository_by_query.has_value());
    ASSERT_EQ(by_query->rows.size(), repository_by_query->rows.size());
    EXPECT_EQ(by_query->rows[0].id, repository_by_query->rows[0].id);
}

TEST(RecordServiceTest, TheRuleIsCheckedInsideTheTransaction) {
    Fixture fixture;
    const auto result = fixture.service->save(a_cue(Id{}));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(fixture.rule->calls(), 1);
    EXPECT_EQ(fixture.rule->depths(), (std::vector<int>{1}));  // the rule runs inside the transaction
}

TEST(RecordServiceTest, RuleRefusingReturnsItsErrorFromInsideTheRunStoresNothingPublishesNothing) {
    Fixture fixture;
    fixture.rule->refuse();
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change&) { ++published; });

    const auto result = fixture.service->save(a_cue(Id{}));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::conflict);
    EXPECT_EQ(result.error().field, "player");
    EXPECT_EQ(fixture.rule->calls(), 1);
    EXPECT_EQ(fixture.transactions->runs(), 1);  // the run opened, the rule refused inside it
    const auto all = fixture.rows->load(Load_options{});
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->rows.size(), 0u);
    EXPECT_EQ(published, 0);
}

TEST(RecordServiceTest, SaveInsideAnOuterRunPublishesOnlyAfterTheOuterRunCommits) {
    Fixture fixture;
    int published = 0;
    Change received{};
    (void)fixture.changes->subscribe([&](const Change& change) {
        received = change;
        ++published;
    });

    std::optional<Id> saved_id;
    const auto outer = fixture.transactions->run([&]() -> std::expected<void, Error> {
        const auto saved = fixture.service->save(a_cue(Id{}));
        if (!saved.has_value()) return std::unexpected(saved.error());
        saved_id = *saved;
        EXPECT_EQ(published, 0);  // nothing yet: the outermost run has not committed
        return {};
    });
    ASSERT_TRUE(outer.has_value());
    ASSERT_TRUE(saved_id.has_value());
    EXPECT_EQ(published, 1);
    EXPECT_EQ(received.table, Describe<Cue>::table);
    EXPECT_EQ(received.id.value, saved_id->value);
}

TEST(RecordServiceTest, SaveInsideAnOuterRunThatFailsPublishesNothing) {
    Fixture fixture;
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change&) { ++published; });

    const Error failure{Error_code::invalid, "f", "the outer work failed"};
    const auto outer = fixture.transactions->run([&]() -> std::expected<void, Error> {
        const auto saved = fixture.service->save(a_cue(Id{}));
        EXPECT_TRUE(saved.has_value());
        return std::unexpected(failure);
    });
    ASSERT_FALSE(outer.has_value());
    EXPECT_EQ(published, 0);
}

TEST(RecordServiceTest, RemoveInsideAnOuterRunThatFailsPublishesNothing) {
    Fixture fixture;
    const auto saved = fixture.service->save(a_cue(Id{}));
    ASSERT_TRUE(saved.has_value());
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change&) { ++published; });

    const Error failure{Error_code::invalid, "f", "the outer work failed"};
    const auto outer = fixture.transactions->run([&]() -> std::expected<void, Error> {
        const auto removed = fixture.service->remove(*saved);
        EXPECT_TRUE(removed.has_value());
        return std::unexpected(failure);
    });
    ASSERT_FALSE(outer.has_value());
    EXPECT_EQ(published, 0);
}

TEST(RecordServiceTest, RuleAcceptingStoresCommitsOncePublishesOnce) {
    Fixture fixture;
    Change received{};
    int published = 0;
    (void)fixture.changes->subscribe([&](const Change& change) {
        received = change;
        ++published;
    });

    const auto result = fixture.service->save(a_cue(Id{}));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(fixture.rule->calls(), 1);
    EXPECT_EQ(fixture.transactions->runs(), 1);
    EXPECT_EQ(published, 1);
    EXPECT_EQ(received.table, Describe<Cue>::table);
    EXPECT_EQ(received.id.value, result->value);
}

TEST(RecordServiceTest, CheckRunsBeforeTheRuleAndAnInvalidRowNeverReachesIt) {
    Fixture fixture;
    Cue cue = a_cue(Id{});
    cue.mass = 0.71;  // out of range
    const auto result = fixture.service->save(cue);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::invalid);
    EXPECT_EQ(result.error().field, "mass");
    EXPECT_EQ(fixture.rule->calls(), 0);
    EXPECT_EQ(fixture.transactions->runs(), 0);
}

TEST(RecordServiceTest, NullRuleThrowsInvalidArgument) {
    const auto rows = std::make_shared<Memory_repository<Cue>>();
    const auto transactions = std::make_shared<Memory_transactions>();
    const auto changes = std::make_shared<Change_hub>();
    const auto rule = std::make_shared<Counting_rule>(transactions);

    EXPECT_THROW({ Record_service<Cue> service(rows, transactions, changes, nullptr); },
                 std::invalid_argument);
    EXPECT_NO_THROW(Record_service<Cue> service(rows, transactions, changes, rule));
}

TEST(RecordServiceTest, NullDependencyThrowsInvalidArgument) {
    const auto rows = std::make_shared<Memory_repository<Cue>>();
    const auto transactions = std::make_shared<Memory_transactions>();
    const auto changes = std::make_shared<Change_hub>();

    const auto rule = std::make_shared<Counting_rule>(transactions);
    EXPECT_THROW({ Record_service<Cue> service(nullptr, transactions, changes, rule); },
                 std::invalid_argument);
    EXPECT_THROW({ Record_service<Cue> service(rows, nullptr, changes, rule); }, std::invalid_argument);
    EXPECT_THROW({ Record_service<Cue> service(rows, transactions, nullptr, rule); },
                 std::invalid_argument);
}

}  // namespace