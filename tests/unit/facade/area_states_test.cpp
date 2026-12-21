#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>

#include <zerox/facade/area_states.hpp>

namespace {

using zerox::facade::Area_state;
using zerox::facade::Area_states;

// The state an area keeps: the flag says its destructor ran.
class Probe : public Area_state {
public:
    explicit Probe(bool* flag = nullptr) : m_flag(flag) {}
    ~Probe() override {
        if (m_flag != nullptr) {
            *m_flag = true;
        }
    }

private:
    bool* m_flag;
};

class Other_probe : public Area_state {};

TEST(AreaStatesTest, AStateIsMadeAtItsFirstUseAndTheSameAfterwards) {
    int calls = 0;
    Area_states areas;
    Area_state* const first = &areas.of<Probe>([&] {
        ++calls;
        return std::make_unique<Probe>();
    });
    Area_state* const second = &areas.of<Probe>([&] {
        ++calls;
        return std::make_unique<Probe>();
    });
    EXPECT_EQ(first, second);
    EXPECT_EQ(calls, 1);
}

TEST(AreaStatesTest, TwoStateTypesGetTwoStates) {
    int probe_calls = 0;
    int other_calls = 0;
    Area_states areas;
    Area_state* const probe = &areas.of<Probe>([&] {
        ++probe_calls;
        return std::make_unique<Probe>();
    });
    Area_state* const other = &areas.of<Other_probe>([&] {
        ++other_calls;
        return std::make_unique<Other_probe>();
    });
    EXPECT_NE(probe, other);
    EXPECT_EQ(probe_calls, 1);
    EXPECT_EQ(other_calls, 1);
}

TEST(AreaStatesTest, AMakeThatThrowsLeavesNoStateAndTheNextUseMakesIt) {
    int calls = 0;
    Area_states areas;
    EXPECT_THROW((void)areas.of<Probe>([&] -> std::unique_ptr<Probe> {
                     throw std::runtime_error("no state today");
                 }),
                 std::runtime_error);
    Area_state* const made = &areas.of<Probe>([&] {
        ++calls;
        return std::make_unique<Probe>();
    });
    EXPECT_NE(made, nullptr);
    EXPECT_EQ(calls, 1);
}

TEST(AreaStatesTest, TheStatesAreDestroyedWithTheirSlots) {
    bool destroyed = false;
    {
        Area_states areas;
        (void)areas.of<Probe>([&] { return std::make_unique<Probe>(&destroyed); });
    }
    EXPECT_TRUE(destroyed);
}

}  // namespace