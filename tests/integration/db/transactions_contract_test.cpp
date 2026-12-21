#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <zerox/core/error.hpp>
#include <zerox/core/transactions.hpp>
#include <zerox/db/sqlite_db.hpp>
#include <zerox/testing/fakes.hpp>
#include <zerox/testing/temp_dir.hpp>

namespace {

using zerox::core::Error;
using zerox::core::Error_code;
using zerox::core::ITransactions;
using zerox::db::Sqlite_db;
using zerox::testing::Memory_transactions;
using zerox::testing::Temp_dir;

class Memory_transactions_maker {
public:
    static std::shared_ptr<ITransactions> make(const std::filesystem::path& path) {
        (void)path;
        return std::make_shared<Memory_transactions>();
    }
};

class Sqlite_db_maker {
public:
    static std::shared_ptr<ITransactions> make(const std::filesystem::path& path) {
        auto opened = Sqlite_db::open(path);
        EXPECT_TRUE(opened.has_value());
        if (!opened.has_value()) return nullptr;
        return *opened;
    }
};

using TransactionTypes = ::testing::Types<Memory_transactions_maker, Sqlite_db_maker>;

// The contract, proved once for both implementations: the same body runs on the fake and on SQLite.
template <typename TransactionsMaker>
class TransactionsContract : public ::testing::Test {};

TYPED_TEST_SUITE(TransactionsContract, TransactionTypes);

TYPED_TEST(TransactionsContract, AnActionRegisteredInARunRunsOnceAfterTheWorkAndBeforeRunReturns) {
    Temp_dir dir{"contract_action_once"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int ran = 0;
    const auto result = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&] { ++ran; });
        EXPECT_EQ(ran, 0);  // not yet: the work has not committed
        return {};
    });
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(ran, 1);
}

TYPED_TEST(TransactionsContract, AnActionOfARunWhoseWorkFailsNeverRuns) {
    Temp_dir dir{"contract_action_work_fails"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int ran = 0;
    const Error failure{Error_code::invalid, "f", "the work decided to fail"};
    const auto result = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&] { ++ran; });
        return std::unexpected(failure);
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().detail, failure.detail);
    EXPECT_EQ(ran, 0);
}

TYPED_TEST(TransactionsContract, AnActionOfANestedRunWaitsForTheOutermostCommit) {
    Temp_dir dir{"contract_action_nested_waits"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int ran = 0;
    std::expected<void, Error> nested_result{};
    const auto outer = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&] { ++ran; });
        nested_result = transactions->run([]() -> std::expected<void, Error> { return {}; });
        if (!nested_result.has_value()) return nested_result;
        EXPECT_EQ(ran, 0);  // the nested run succeeded, the outermost has not committed
        return {};
    });
    ASSERT_TRUE(nested_result.has_value());
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(ran, 1);
}

TYPED_TEST(TransactionsContract, ANestedRunThatFailsReturnsItsErrorDropsItsActionsAndTheOuterRunStillCommitsItsOwn) {
    Temp_dir dir{"contract_nested_fails"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int outer_ran = 0;
    int nested_ran = 0;
    const Error failure{Error_code::invalid, "n", "the nested work failed"};
    const auto outer = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&] { ++outer_ran; });
        const auto nested = transactions->run([&]() -> std::expected<void, Error> {
            transactions->after_commit([&] { ++nested_ran; });
            return std::unexpected(failure);
        });
        if (!nested.has_value()) {
            EXPECT_EQ(nested.error().detail, failure.detail);  // its error comes back to the outer work
        }
        return {};  // the outer work decides: it commits its own
    });
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(outer_ran, 1);
    EXPECT_EQ(nested_ran, 0);
}

TYPED_TEST(TransactionsContract, AnOuterRunThatFailsDropsTheActionsOfItsNestedRuns) {
    Temp_dir dir{"contract_outer_fails"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int ran = 0;
    const Error failure{Error_code::invalid, "o", "the outer work failed"};
    const auto outer = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&] { ++ran; });
        const auto nested = transactions->run([&]() -> std::expected<void, Error> {
            transactions->after_commit([&] { ++ran; });
            return {};
        });
        EXPECT_TRUE(nested.has_value());
        return std::unexpected(failure);
    });
    ASSERT_FALSE(outer.has_value());
    EXPECT_EQ(ran, 0);
}

TYPED_TEST(TransactionsContract, AfterCommitOutsideARunThrowsLogicError) {
    Temp_dir dir{"contract_action_outside"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    EXPECT_THROW(transactions->after_commit([] {}), std::logic_error);
}

TYPED_TEST(TransactionsContract, AnActionMayStartANewRunThatCommitsOnItsOwn) {
    Temp_dir dir{"contract_action_new_run"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    bool inner_succeeded = false;
    const auto outer = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([&]() -> void {
            const auto inner = transactions->run([]() -> std::expected<void, Error> { return {}; });
            inner_succeeded = inner.has_value();
        });
        return {};
    });
    ASSERT_TRUE(outer.has_value());
    EXPECT_TRUE(inner_succeeded);
}

TYPED_TEST(TransactionsContract, AThrowingActionDoesNotStopTheOthersAndRunReturnsTheAfterCommitError) {
    Temp_dir dir{"contract_action_throws"};
    auto transactions = TypeParam::make(dir.path("tx.db"));
    ASSERT_NE(transactions, nullptr);

    int ran = 0;
    const auto result = transactions->run([&]() -> std::expected<void, Error> {
        transactions->after_commit([]() -> void { throw std::runtime_error("the action failed"); });
        transactions->after_commit([&] { ++ran; });
        return {};
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, Error_code::storage);
    EXPECT_EQ(result.error().field, "after_commit");
    EXPECT_EQ(result.error().detail, "the action failed");
    EXPECT_EQ(ran, 1);
}

}  // namespace