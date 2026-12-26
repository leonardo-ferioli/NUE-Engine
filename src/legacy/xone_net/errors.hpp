// The numbers of Windows Sockets: errors, and the constants that programs pass. Those of the host are in host/, and nowhere else.
#pragma once
#include <cstdint>

namespace nue::legacy::xone::net {

enum Error : int32_t {
    kOk = 0, kAborted = 995 /* WSA_OPERATION_ABORTED */, kIncomplete = 996, kPending = 997, kInvalidHandle = 6, kNotEnoughMemory = 8, kInvalidParameter = 87,
    kInterrupted = 10004, kAccess = 10013, kFault = 10014, kInvalid = 10022, kTooMany = 10024, kWouldBlock = 10035, kInProgress = 10036, kAlready = 10037, kNotSocket = 10038,
    kNeedsDestination = 10039, kMessageSize = 10040, kWrongProtocol = 10041, kNoOption = 10042, kNoProtocol = 10043, kNoSocketType = 10044, kNotSupported = 10045, kNoFamily = 10047,
    kAddressInUse = 10048, kAddressNotAvailable = 10049, kNetworkDown = 10050, kNetworkUnreachable = 10051, kNetworkReset = 10052, kConnectionAborted = 10053, kConnectionReset = 10054,
    kNoBuffers = 10055, kIsConnected = 10056, kNotConnected = 10057, kShutDown = 10058, kTimedOut = 10060, kRefused = 10061, kHostDown = 10064, kHostUnreachable = 10065,
    kVersionNotSupported = 10092, kNotInitialised = 10093, kTypeNotFound = 10109, kHostNotFound = 11001, kTryAgain = 11002, kNoRecovery = 11003, kNoData = 11004,
};
enum : int32_t { kInet = 2, kInet6 = 23, kStream = 1, kDatagram = 2, kTcp = 6, kUdp = 17 };
enum : uint32_t { kOutOfBand = 1, kPeek = 2, kDontRoute = 4, kWaitAll = 8, kPartial = 0x8000 };                 // MSG_

}  // namespace nue::legacy::xone::net
