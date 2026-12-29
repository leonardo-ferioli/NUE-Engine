// The numbers that sceSysmoduleLoadModule and its internal twin take. Facts from the public headers of OpenOrbis and the table of shadPS4 (docs/THIRD_PARTY_PS4.md).
#include "process/sysmodule.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ps4::system::process {
namespace {

constexpr uint32_t kInternal = 0x80000000;

constexpr SystemModuleId kIds[] = {
    {0x06, "Fiber"}, {0x07, "Ult"}, {0x0B, "Ngs2"}, {0x17, "Xml"}, {0x19, "NpUtility"}, {0x1A, "Voice"}, {0x1B, "VoiceQos"}, {0x1C, "NpMatching2"}, {0x1E, "NpScoreRanking"},
    {0x21, "Rudp"}, {0x2C, "NpTus"}, {0x38, "Face", kFromTitle}, {0x39, "Smart", kFromTitle}, {0x80, "Json", 0, 0x02FFFFFF}, {0x81, "GameLiveStreaming"}, {0x82, "CompanionUtil"},
    {0x83, "PlayGo"}, {0x84, "Font"}, {0x85, "VideoRecording"}, {0x86, "S3DConversion", kFromTitle}, {0x88, "Audiodec"}, {0x8A, "JpegDec"}, {0x8B, "JpegEnc"}, {0x8C, "PngDec"},
    {0x8D, "PngEnc"}, {0x8E, "Videodec"}, {0x8F, "Move"}, {0x91, "PadTracker"}, {0x92, "Depth"}, {0x93, "Hand", kFromTitle}, {0x95, "Ime"}, {0x96, "ImeDialog"}, {0x97, "NpParty"},
    {0x98, "FontFt"}, {0x99, "FreeTypeOt"}, {0x9A, "FreeTypeOl"}, {0x9B, "FreeTypeOptOl"}, {0x9C, "ScreenShot"}, {0x9D, "NpAuth"}, {0x9F, "Sulpha", kForDevelopers},
    {0xA0, "SaveDataDialog"}, {0xA2, "InvitationDialog"}, {0xA3, "Keyboard", kForDevelopers}, {0xA4, "MsgDialog"}, {0xA5, "AvPlayer"}, {0xA6, "ContentExport"}, {0xA7, "Audio3d"},
    {0xA8, "NpCommerce"}, {0xA9, "Mouse"}, {0xAA, "CompanionHttpd"}, {0xAB, "WebBrowserDialog"}, {0xAC, "ErrorDialog"}, {0xAD, "NpTrophy"}, {0xAE, "VideoCoreInterface"},
    {0xAF, "VideoCoreServerInterface"}, {0xB0, "NpSnsFacebookDialog", 0, 0x06FFFFFF}, {0xB1, "MoveTracker"}, {0xB2, "NpProfileDialog"}, {0xB3, "NpFriendListDialog"},
    {0xB4, "AppContent"}, {0xB5, "NpSignaling"}, {0xB6, "Remoteplay"}, {0xB7, "Usbd"}, {0xB8, "GameCustomDataDialog", 0, 0x074FFFFF}, {0xB9, "NpEulaDialog"}, {0xBA, "Random"},
    {0xBC, "M4aacEnc"}, {0xBD, "AudiodecCpu"}, {0xBE, "AudiodecCpuDdp"}, {0xC0, "AudiodecCpuM4aac"}, {0xC1, "Bemp2sys"}, {0xC2, "Beisobmf"}, {0xC3, "PlayReady"},
    {0xC4, "VideoNativeExtEssential"}, {0xC5, "Zlib"}, {0xC6, "DtcpIp"}, {0xC7, "ContentSearch"}, {0xC8, "ShareUtility"}, {0xC9, "AudiodecCpuDtsHdLbr"}, {0xCA, "Deci4h", kForDevelopers},
    {0xCB, "HeadTracker", kFromTitle}, {0xCC, "GameUpdate"}, {0xCD, "AutoMounterClient"}, {0xCE, "SystemGesture"}, {0xCF, "Videodec2"}, {0xD0, "Vdecwrap"}, {0xD1, "At9Enc"},
    {0xD2, "ConvertKeycode"}, {0xD3, "SharePlay"}, {0xD4, "Hmd"}, {0xD5, "UsbStorage"}, {0xD6, "UsbStorageDialog"}, {0xD7, "DiscMap"}, {0xD8, "FaceTracker", kFromTitle},
    {0xD9, "HandTracker", kFromTitle}, {0xDA, "NpSnsYouTubeDialog"}, {0xDC, "ProfileCacheExternal"}, {0xDD, "MusicPlayerService"}, {0xDE, "SpSysCallWrapper"}, {0xDF, "Ps2EmuMenuDialog"},
    {0xE0, "NpSnsDailyMotionDialog"}, {0xE1, "AudiodecCpuHevag"}, {0xE2, "LoginDialog"}, {0xE3, "LoginService"}, {0xE4, "SigninDialog"}, {0xE5, "Vdecsw"}, {0xE6, "CustomMusicCore"},
    {0xE7, "Json2"}, {0xE8, "AudioLatencyEstimation", kFromTitle}, {0xE9, "WkFontConfig"}, {0xEA, "VorbisDec"}, {0xEB, "HmdSetupDialog"}, {0xED, "VrTracker"}, {0xEE, "ContentDelete"},
    {0xEF, "ImeBackend"}, {0xF0, "NetCtlApDialog"}, {0xF1, "PlayGoDialog"}, {0xF2, "SocialScreen"}, {0xF3, "EditMp4"}, {0xF5, "PsmKitSystem"}, {0xF6, "TextToSpeech"},
    {0xF7, "NpToolkit", kFromTitle}, {0xF8, "CustomMusicService"}, {0xF9, "ClSysCallWrapper"}, {0xFA, "SystemLogger"}, {0xFB, "BluetoothHid"}, {0xFC, "VideoDecoderArbitration"},
    {0xFD, "VrServiceDialog"}, {0xFE, "JobManager", kFromTitle}, {0xFF, "ShareFactoryUtil"}, {0x100, "SocialScreenDialog"}, {0x101, "NpSnsDialog"}, {0x102, "NpToolkit2", kFromTitle},
    {0x103, "SrcUtl"}, {0x104, "DiscId"}, {0x105, "NpUniversalDataSystem"}, {0x106, "Keyboard"}, {0x107, "Gic"}, {0x108, "PlayReady2"}, {0x109, "HdrScopes", kForDevelopers},
    {0x10C, "CesCs"}, {0x10D, "PlayerInvitationDialog"}, {0x112, "NpSessionSignaling"}, {0x113, "NpEntitlementAccess"}, {0x115, "NpCppWebApi", kFromTitle}, {0x116, "HubAppUtil"},
    {0x11A, "NpPartner001"}, {0x12F, "FontGs"}, {0x135, "FontGsm", kFromTitle}, {0x138, "NpPartnerSubscription"}, {0x139, "NpAuthAuthorizedAppDialog"},

    {kInternal | 0x01, "AudioOut"}, {kInternal | 0x02, "AudioIn"}, {kInternal | 0x03, "Avcap"}, {kInternal | 0x04, "SysCore"}, {kInternal | 0x07, "CdlgUtilServer"},
    {kInternal | 0x09, "NetCtl"}, {kInternal | 0x0A, "Http"}, {kInternal | 0x0B, "Ssl2"}, {kInternal | 0x0C, "NpCommon"}, {kInternal | 0x0D, "NpManager"}, {kInternal | 0x0E, "NpWebApi"},
    {kInternal | 0x0F, "SaveData"}, {kInternal | 0x10, "SystemService"}, {kInternal | 0x11, "UserService"}, {kInternal | 0x12, "VisionManager"}, {kInternal | 0x13, "Ac3Enc"},
    {kInternal | 0x14, "AppInstUtil"}, {kInternal | 0x15, "VdecCore"}, {kInternal | 0x16, "VencCore"}, {kInternal | 0x17, "HidControl"}, {kInternal | 0x18, "CommonDialog"},
    {kInternal | 0x19, "Perf", kForDevelopers}, {kInternal | 0x1A, "Camera"}, {kInternal | 0x1B, "NpSns"}, {kInternal | 0x1C, "Net"}, {kInternal | 0x1D, "Ipmi"},
    {kInternal | 0x1E, "Mbus"}, {kInternal | 0x1F, "RegMgr"}, {kInternal | 0x20, "Rtc"}, {kInternal | 0x21, "AvSetting"}, {kInternal | 0x22, "VideoOut"}, {kInternal | 0x23, "Ajm"},
    {kInternal | 0x24, "Pad"}, {kInternal | 0x25, "Dbg", kForDevelopers}, {kInternal | 0x26, "SysUtil"}, {kInternal | 0x27, "Marlin"}, {kInternal | 0x28, "DtsEnc"},
    {kInternal | 0x29, "Dipsw"}, {kInternal | 0x2A, "Bgft"}, {kInternal | 0x2B, "AudiodecCpuDts"}, {kInternal | 0x2D, "AudiodecCpuDtsHdMa"}, {kInternal | 0x2E, "AudiodecCpuLpcm"},
    {kInternal | 0x2F, "IduUtil"}, {kInternal | 0x30, "Psm"}, {kInternal | 0x31, "KbEmulate"}, {kInternal | 0x32, "AppChecker"}, {kInternal | 0x33, "NpGriefReport"},
    {kInternal | 0x34, "Web"}, {kInternal | 0x35, "VdecSavc"}, {kInternal | 0x36, "VdecSavc2"}, {kInternal | 0x37, "Vshctl"}, {kInternal | 0x39, "GpuException"},
    {kInternal | 0x3C, "VdecShevc"}, {kInternal | 0x3F, "BackupRestoreUtil"}, {kInternal | 0x41, "TtsCoreEnUs"}, {kInternal | 0x42, "TtsCoreJp"}, {kInternal | 0x43, "OpusCeltEnc"},
    {kInternal | 0x44, "OpusCeltDec"}, {kInternal | 0x46, "VideoOutSecondary"}, {kInternal | 0x47, "GnmResourceRegistration"}, {kInternal | 0x48, "Mat", kForDevelopers},
    {kInternal | 0x50, "AvPlayerStreaming"}, {kInternal | 0x52, "GnmDriver"}, {kInternal | 0x65, "LibreSsl"}, {kInternal | 0x68, "OpusSilkEnc"}, {kInternal | 0x69, "OpusDec"},
    {kInternal | 0x6A, "WebKit2"}, {kInternal | 0x8C, "Http2"}, {kInternal | 0x8D, "NpGameIntent"}, {kInternal | 0x8F, "NpWebApi2"}, {kInternal | 0xB8, "LibreSsl3"},
};

constexpr bool in_order() {
    for (size_t i = 1; i < std::size(kIds); ++i) if (kIds[i - 1].id >= kIds[i].id) return false;
    return true;
}
static_assert(in_order());

}  // namespace

const SystemModuleId* system_module_id(uint32_t id) {
    const auto* const place = std::lower_bound(std::begin(kIds), std::end(kIds), id, [](const SystemModuleId& m, uint32_t wanted) { return m.id < wanted; });
    return place != std::end(kIds) && place->id == id ? place : nullptr;
}
std::string file_name(const SystemModuleId& module) { return std::string("libSce") + module.name; }

}  // namespace nue::legacy::ps4::system::process
