#pragma once
#include <atomic>
#include <cstdint>
static constexpr wchar_t frameScreenProp[]=L"PhotoshopMenu.FrameKey.ScreenMode.v1";
static constexpr wchar_t frameSoloProp[]=L"PhotoshopMenu.FrameKey.ShiftSolo.v1";
static constexpr wchar_t frameEndpointClass[]=L"PhotoshopMenu.FrameKey.v1";
static constexpr wchar_t frameOwnerProp[]=L"PhotoshopMenu.FrameKey.Owner.v1";
static constexpr wchar_t frameRootProp[]=L"PhotoshopMenu.FrameKey.Root.v1";
static constexpr wchar_t frameFocusProp[]=L"PhotoshopMenu.FrameKey.Focus.v1";
static constexpr wchar_t frameIdProp[]=L"PhotoshopMenu.FrameKey.Id.v1";
static constexpr wchar_t frameEpochProp[]=L"PhotoshopMenu.FrameKey.Epoch.v1";
static constexpr wchar_t frameCurrentProp[]=L"PhotoshopMenu.FrameKey.Current.v1";
static constexpr wchar_t frameTickProp[]=L"PhotoshopMenu.FrameKey.Tick.v1";
static constexpr wchar_t frameHostProp[]=L"PhotoshopMenu.FrameKey.Host.v1";
static constexpr wchar_t frameBeginName[]=L"PhotoshopMenu.FrameKey.Begin.v1";
static constexpr wchar_t frameCommitName[]=L"PhotoshopMenu.FrameKey.Commit.v1";
static constexpr wchar_t frameRestoreName[]=L"PhotoshopMenu.FrameKey.Restore.v1";
static constexpr wchar_t frameMessageTimeProp[]=L"PhotoshopMenu.FrameKey.MessageTime.v1";
static constexpr wchar_t frameActiveProp[]=L"PhotoshopMenu.FrameKey.Active.v1";
static constexpr wchar_t frameReleaseName[]=L"PhotoshopMenu.FrameKey.Release.v1";
static constexpr wchar_t frameReleasedProp[]=L"PhotoshopMenu.FrameKey.Released.v1";
static constexpr wchar_t frameReleaseTimeProp[]=L"PhotoshopMenu.FrameKey.ReleaseTime.v1";
static constexpr wchar_t frameActiveRootProp[]=L"PhotoshopMenu.FrameKey.ActiveRoot.v1";
// H-10 Step 1: Observe-only missed CapsLock notification from PS UI thread.
static constexpr wchar_t capsClaimTickProp[]=L"PhotoshopMenu.Caps.ClaimTick.v1";
static constexpr wchar_t capsMissedName[]=L"PhotoshopMenu.Caps.Missed.v1";
static constexpr wchar_t capsClaimMapPrefix[]=L"Local\\PhotoshopMenu.CapsClaim.v1.";
struct CapsClaimShared {
    std::atomic<std::uint64_t> claimTickMs;
    std::atomic<std::uint64_t> claimSeq;
    std::atomic<std::uint32_t> capsTimeMs;
    std::atomic<std::uint32_t> reserved;
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "CapsClaimShared must be lock-free");
static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "CapsClaimShared must be lock-free");
