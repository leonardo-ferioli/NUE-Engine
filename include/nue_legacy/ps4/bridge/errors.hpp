// Error numbers a title sees. libkernel's sceXxx functions return 0x80020000 + errno; the functions with POSIX names return -1 and set errno (services().set_errno).
// The numbers of errno are FreeBSD's, which are not the host's: `errno_of_host` translates. Each library's own codes live with it (audio 0x8026xxxx, pad 0x8092xxxx ...).
#pragma once
#include <cstdint>

namespace nue::legacy::ps4 {

enum Errno : int32_t {
    kEPERM = 1, kENOENT = 2, kESRCH = 3, kEINTR = 4, kEIO = 5, kENXIO = 6, kE2BIG = 7, kEBADF = 9, kECHILD = 10, kEDEADLK = 11, kENOMEM = 12, kEACCES = 13, kEFAULT = 14, kEBUSY = 16,
    kEEXIST = 17, kEXDEV = 18, kENODEV = 19, kENOTDIR = 20, kEISDIR = 21, kEINVAL = 22, kENFILE = 23, kEMFILE = 24, kENOTTY = 25, kEFBIG = 27, kENOSPC = 28, kESPIPE = 29, kEROFS = 30,
    kEMLINK = 31, kEPIPE = 32, kEDOM = 33, kERANGE = 34, kEAGAIN = 35, kEINPROGRESS = 36, kEALREADY = 37, kENOTSOCK = 38, kEDESTADDRREQ = 39, kEMSGSIZE = 40, kEPROTOTYPE = 41,
    kENOPROTOOPT = 42, kEPROTONOSUPPORT = 43, kEOPNOTSUPP = 45, kEAFNOSUPPORT = 47, kEADDRINUSE = 48, kEADDRNOTAVAIL = 49, kENETDOWN = 50, kENETUNREACH = 51, kECONNABORTED = 53,
    kECONNRESET = 54, kENOBUFS = 55, kEISCONN = 56, kENOTCONN = 57, kETIMEDOUT = 60, kECONNREFUSED = 61, kENAMETOOLONG = 63, kEHOSTDOWN = 64, kEHOSTUNREACH = 65, kENOTEMPTY = 66,
    kENOSYS = 78, kEOVERFLOW = 84, kECANCELED = 85, kEILSEQ = 86,
};

constexpr int32_t kernel_error(int32_t errno_number) { return static_cast<int32_t>(0x80020000u + static_cast<uint32_t>(errno_number)); }
int32_t errno_of_host(int host_errno);                  // the host's errno as FreeBSD's; kEIO for one the console does not have

}  // namespace nue::legacy::ps4
