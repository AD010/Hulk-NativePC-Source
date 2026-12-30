#include "xam/xam.h"

// USA 6534 XAM imports that are present in the authenticated retail image but
// absent from the project's older pinned XEXRecomp snapshot. These are
// source-backed offline/host fallbacks; no Xbox Live service is fabricated.

namespace kernel {

using namespace xam;

// (machine id out): an offline Windows installation is not signed into Xbox Live.
XAM_EXPORT(0x135, XNetLogonGetMachineID) {
    constexpr uint32_t kNotSignedIn = 0x80151802;
    W64(a[0], 0);
    return kNotSignedIn;
}

// (XUID): this host profile has no Xbox Live membership.
XAM_EXPORT(0x217, XamUserGetMembershipTierFromXUID) {
    return 0;
}

// (XUID): the USA title's offline locale resolves to country code 103.
XAM_EXPORT(0x218, XamUserGetOnlineCountryFromXUID) {
    return 103;
}

// (type, title, tile id, user, buffer, pitch, height, overlapped):
// no Xbox Live gamer-picture cache is available on the native host.
XAM_EXPORT(0x2F5, XamReadTile) {
    return Complete(a[7], kErrorNotFound);
}

// (picture key, title out, large tile out, small tile out): no offline tile key.
XAM_EXPORT(0x30A, XamParseGamerTileKey) {
    return kErrorNotFound;
}

// These system UI entry points are deliberately routed through the XEXRecomp
// runtime's existing UI notification path, matching the current upstream
// project's offline fallback. They do not claim to implement Xbox dashboard UI.
XAM_EXPORT(0x2C0, XamShowMessagesUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2CC, XamShowMessageComposeUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2C5, XamShowAchievementsUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2C7, XamShowMarketplaceUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2C8, XamShowPlayersUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2CD, XamShowGameInviteUI) {
    ShowUi();
    return kErrorSuccess;
}

XAM_EXPORT(0x2CE, XamShowFriendRequestUI) {
    ShowUi();
    return kErrorSuccess;
}

// (.., result out, overlapped): without a registered native message-box UI,
// preserve the retail runtime's focus-button fallback and overlapped completion.
XAM_EXPORT(0x2CA, XamShowMessageBoxUI) {
    ShowUi();
    if (a[7]) W32(a[7], a[5]);
    return Complete(a[8], kErrorSuccess);
}

}  // namespace kernel
