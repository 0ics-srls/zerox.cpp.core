#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/utc_time.hpp>
#include <zerox/facade/c_convert.hpp>
#include <zerox/testing/sample_builders.hpp>
#include <zerox/testing/sample_records.hpp>

namespace {

using zerox::core::Error_code;
using zerox::core::Id;
using zerox::core::Utc_time;
using zerox::facade::from_c;
using zerox::facade::to_c;
using zerox::testing::a_recording;
using zerox::testing::a_session;
using zerox::testing::Recording;
using zerox::testing::Session;
using zerox::testing::Tip_shape;

// The C side of the mission's table: int64_t, bool, micros since 1970 UTC, {has_value; value}
// optionals, a char text name, a C enum.
struct name_c {
    char text[32] = {};
};
struct optional_int_c {
    bool has_value = false;
    int64_t value = 0;
};
struct optional_double_c {
    bool has_value = false;
    double value = 0.0;
};
struct optional_name_c {
    bool has_value = false;
    name_c value = {};
};
enum c_tip { C_TIP_DIME, C_TIP_NICKEL };
struct optional_tip_c {
    bool has_value = false;
    c_tip value = C_TIP_DIME;
};

struct session_c {
    int64_t id = 0;
    int64_t player = 0;
    optional_int_c cue = {};
    int64_t shots = 0;
    bool finished = false;
    int64_t started = 0;
    optional_int_c ended = {};
    optional_double_c score = {};
    optional_name_c note = {};
    optional_tip_c tip = {};
};

// The C side of a blob: a fixed buffer of bytes and the count.
struct bytes_c {
    unsigned char data[32] = {};
    size_t size = 0;
};
struct optional_bytes_c {
    bool has_value = false;
    bytes_c value = {};
};
struct recording_c {
    int64_t id = 0;
    int64_t length = 0;
    bytes_c data = {};
    optional_int_c pause = {};
    optional_bytes_c thumbnail = {};
};

// A record with a floating duration: the conversion needs PFR only, no Describe.
struct Span_record {
    Id id;
    std::chrono::duration<double> span;
};
struct span_c {
    int64_t id = 0;
    double span = 0.0;
};

// 2026-12-21T10:30:00.123456Z, the microseconds since 1970-01-01T00:00:00Z.
constexpr std::int64_t micros_of_instant = 1797849000123456;

TEST(CConvertTest, FullSessionRoundTripsThroughTheCRow) {
    Session session = a_session(Id{7});
    session.id = Id{3};
    session.cue = Id{5};
    session.shots = 42;
    session.finished = true;
    session.started = Utc_time{std::chrono::microseconds{micros_of_instant}};
    session.ended = Utc_time{std::chrono::microseconds{micros_of_instant + 60000000}};
    session.score = 0.25;
    session.note = "nota";
    session.tip = Tip_shape::nickel;

    const session_c row = to_c<Session, session_c>(session);
    EXPECT_EQ(row.id, 3);
    EXPECT_EQ(row.player, 7);
    EXPECT_TRUE(row.cue.has_value);
    EXPECT_EQ(row.cue.value, 5);
    EXPECT_EQ(row.shots, 42);
    EXPECT_TRUE(row.finished);
    EXPECT_EQ(row.started, micros_of_instant);
    EXPECT_TRUE(row.ended.has_value);
    EXPECT_EQ(row.ended.value, micros_of_instant + 60000000);
    EXPECT_TRUE(row.score.has_value);
    EXPECT_DOUBLE_EQ(row.score.value, 0.25);
    EXPECT_TRUE(row.note.has_value);
    EXPECT_STREQ(row.note.value.text, "nota");
    EXPECT_TRUE(row.tip.has_value);
    EXPECT_EQ(row.tip.value, C_TIP_NICKEL);

    const auto back = from_c<Session>(row);
    ASSERT_TRUE(back.has_value());
    const Session& got = *back;
    EXPECT_EQ(got.id, session.id);
    EXPECT_EQ(got.player, session.player);
    EXPECT_EQ(got.cue, session.cue);
    EXPECT_EQ(got.shots, session.shots);
    EXPECT_EQ(got.finished, session.finished);
    EXPECT_EQ(got.started, session.started);
    EXPECT_EQ(got.ended, session.ended);
    EXPECT_EQ(got.score, session.score);
    EXPECT_EQ(got.note, session.note);
    EXPECT_EQ(got.tip, session.tip);
}

TEST(CConvertTest, EmptyOptionalsBecomeFalseAndComeBackEmptyWhateverTheCValueHolds) {
    Session session = a_session(Id{7});  // every optional empty
    session_c row = to_c<Session, session_c>(session);
    EXPECT_FALSE(row.cue.has_value);
    EXPECT_FALSE(row.ended.has_value);
    EXPECT_FALSE(row.score.has_value);
    EXPECT_FALSE(row.note.has_value);
    EXPECT_FALSE(row.tip.has_value);

    // The C values are ignored when has_value is false.
    row.cue.value = 99;
    row.ended.value = 99;
    row.score.value = 9.9;
    row.note.value.text[0] = 'x';
    row.tip.value = C_TIP_NICKEL;
    const auto back = from_c<Session>(row);
    ASSERT_TRUE(back.has_value());
    EXPECT_FALSE(back->cue.has_value());
    EXPECT_FALSE(back->ended.has_value());
    EXPECT_FALSE(back->score.has_value());
    EXPECT_FALSE(back->note.has_value());
    EXPECT_FALSE(back->tip.has_value());
}

TEST(CConvertTest, OptionalNameWithoutTerminatorAndOptionalEnumOutsideTheSetAreInvalid) {
    Session session = a_session(Id{7});
    session.note = "x";
    session_c row = to_c<Session, session_c>(session);
    std::memset(row.note.value.text, 'a', sizeof(row.note.value.text));  // no terminator
    const auto bad_name = from_c<Session>(row);
    ASSERT_FALSE(bad_name.has_value());
    EXPECT_EQ(bad_name.error().code, Error_code::invalid);
    EXPECT_EQ(bad_name.error().field, "note");

    Session other = a_session(Id{7});
    other.tip = Tip_shape::dime;
    session_c other_row = to_c<Session, session_c>(other);
    // A C caller may put any integer in a C enum: the bytes are the integer they are (raw_value's
    // own note), so the out-of-range value goes in through its bytes, not a cast the analyzer
    // refuses.
    const std::underlying_type_t<c_tip> out_of_set = 42;
    std::memcpy(&other_row.tip.value, &out_of_set, sizeof(out_of_set));
    const auto bad_enum = from_c<Session>(other_row);
    ASSERT_FALSE(bad_enum.has_value());
    EXPECT_EQ(bad_enum.error().code, Error_code::invalid);
    EXPECT_EQ(bad_enum.error().field, "tip");
}

TEST(CConvertTest, UtcTimeIsTheMicrosecondsSince1970Utc) {
    Session session = a_session(Id{7});
    session.started = Utc_time{std::chrono::microseconds{micros_of_instant}};
    const session_c row = to_c<Session, session_c>(session);
    EXPECT_EQ(row.started, 1797849000123456);
    const auto back = from_c<Session>(row);
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(back->started, session.started);
}

TEST(CConvertTest, RecordingRoundTripsThroughTheCRow) {
    const Recording recording = a_recording();
    const recording_c row = to_c<Recording, recording_c>(recording);
    EXPECT_EQ(row.id, recording.id.value);
    EXPECT_EQ(row.length, 1500);
    EXPECT_EQ(row.data.size, 2);
    EXPECT_EQ(row.data.data[0], 0x00);
    EXPECT_EQ(row.data.data[1], 0xFF);
    ASSERT_TRUE(row.pause.has_value);
    EXPECT_EQ(row.pause.value, 250);
    ASSERT_TRUE(row.thumbnail.has_value);
    EXPECT_EQ(row.thumbnail.value.size, 2);
    EXPECT_EQ(row.thumbnail.value.data[0], 0x89);
    EXPECT_EQ(row.thumbnail.value.data[1], 0x50);

    const auto back = from_c<Recording>(row);
    ASSERT_TRUE(back.has_value());
    const Recording& got = *back;
    EXPECT_EQ(got.id, recording.id);
    EXPECT_EQ(got.length, recording.length);
    EXPECT_EQ(got.data, recording.data);
    EXPECT_EQ(got.pause, recording.pause);
    EXPECT_EQ(got.thumbnail, recording.thumbnail);
}

TEST(CConvertTest, ABlobLargerThanTheBufferKeepsItsWholeSizeInTheCRow) {
    Recording recording = a_recording();
    recording.data.resize(40);
    for (std::size_t i = 0; i < recording.data.size(); ++i) {
        recording.data[i] = static_cast<std::byte>(i);
    }
    const recording_c row = to_c<Recording, recording_c>(recording);
    EXPECT_EQ(row.data.size, 40);
    for (std::size_t i = 0; i < 32; ++i) {
        EXPECT_EQ(row.data.data[i], static_cast<unsigned char>(i));
    }
}

TEST(CConvertTest, ACSizeBeyondTheBufferIsInvalidNamingTheMember) {
    recording_c row = to_c<Recording, recording_c>(a_recording());
    row.data.size = 33;
    const auto back = from_c<Recording>(row);
    ASSERT_FALSE(back.has_value());
    EXPECT_EQ(back.error().code, Error_code::invalid);
    EXPECT_EQ(back.error().field, "data");
}

TEST(CConvertTest, AFloatingDurationIsADoubleCount) {
    const Span_record record{Id{4}, std::chrono::duration<double>{0.25}};
    const span_c row = to_c<Span_record, span_c>(record);
    EXPECT_DOUBLE_EQ(row.span, 0.25);
    const auto back = from_c<Span_record>(row);
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(back->span, record.span);
}

}  // namespace