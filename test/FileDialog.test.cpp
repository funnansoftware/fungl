#include "Test.h"

#include "../example/common/FileDialog.h"

UNIT_TEST(FileDialog, SelectionSurvivesAMoveAndIsDeliveredOnlyOnce)
{
    FileDialog owner;
    auto done = owner.begin();
    ASSERT_TRUE(done);
    EXPECT_TRUE(owner.pending());
    EXPECT_FALSE(owner.begin());
    EXPECT_FALSE(owner.take());
    FileDialog moved{std::move(owner)};
    const std::filesystem::path path{u8"F\u00FCngl.png"};
    done(path);
    done(std::nullopt);
    EXPECT_TRUE(moved.pending());
    auto reply = moved.take();

    if (!reply || !*reply)
    {
        FAIL() << "Expected the selected file";
    }

    EXPECT_EQ(**reply, path);
    EXPECT_FALSE(moved.take());
    EXPECT_FALSE(moved.pending());
}

UNIT_TEST(FileDialog, DistinguishesCancellationFromFailureAndAllowsRetry)
{
    FileDialog dialog;
    dialog.begin()(std::nullopt);
    auto canceled = dialog.take();

    if (!canceled || !*canceled)
    {
        FAIL() << "Expected a cancellation";
    }

    EXPECT_FALSE(**canceled);
    dialog.begin()(std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Dialog unavailable"}});
    auto failed = dialog.take();

    if (!failed || *failed)
    {
        FAIL() << "Expected a failure";
    }

    EXPECT_EQ(failed->error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_TRUE(dialog.begin());
}

UNIT_TEST(FileDialog, LateCallbackCannotReachTheNextOwner)
{
    FileDialog dialog;
    auto stale = dialog.begin();
    dialog = FileDialog{};
    auto current = dialog.begin();
    stale(std::filesystem::path{"stale.png"});
    EXPECT_FALSE(dialog.take());
    current(std::nullopt);
    const auto canceled = dialog.take();

    if (!canceled || !*canceled)
    {
        FAIL() << "Expected a cancellation";
    }

    EXPECT_FALSE(**canceled);
}
