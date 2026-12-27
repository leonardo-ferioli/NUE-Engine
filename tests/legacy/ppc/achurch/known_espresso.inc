// {offset, word, reason}, for the routine as guest.cmake assembles and recompiles it for "espresso".
{0x03164, 0x7C694496, Why::Refused},     // .long 0x7c694496
{0x031E0, 0x7C694497, Why::Refused},     // .long 0x7c694497
{0x03254, 0x7C694416, Why::Refused},     // .long 0x7c694416
{0x032D4, 0x7C694417, Why::Refused},     // .long 0x7c694417
{0x06D38, 0xFC805818, Why::Enabled},     // frsp f4, f11
{0x06DF4, 0xFC601819, Why::Enabled},     // frsp. f3, f3
{0x06E7C, 0xFC69682A, Why::NaN, Host::X64},         // fadd f3, f9, f13
{0x06EB4, 0xFC6A582A, Why::NaN, Host::Arm64},       // fadd f3, f10, f11
{0x06ED4, 0xFC6B082A, Why::Enabled},     // fadd f3, f11, f1
{0x06F00, 0xFC6D482A, Why::Enabled},     // fadd f3, f13, f9
{0x06FB8, 0xFC61182B, Why::Enabled},     // fadd. f3, f1, f3
{0x07094, 0xEC61CAEA, Why::Refused},     // .long 0xec61caea
{0x07104, 0xFC694828, Why::NaN, Host::X64},         // fsub f3, f9, f9
{0x07150, 0xFC6A5828, Why::NaN, Host::Arm64},       // fsub f3, f10, f11
{0x07170, 0xFC6B0828, Why::Enabled},     // fsub f3, f11, f1
{0x0719C, 0xFC6D6828, Why::Enabled},     // fsub f3, f13, f13
{0x07254, 0xFC611829, Why::Enabled},     // fsub. f3, f1, f3
{0x07340, 0xEC7B6AE8, Why::Refused},     // .long 0xec7b6ae8
{0x0740C, 0xFC690032, Why::NaN, Host::X64},         // fmul f3, f9, f0
{0x07424, 0xFC600372, Why::NaN, Host::X64},         // fmul f3, f0, f13
{0x0745C, 0xFC6A02F2, Why::NaN, Host::Arm64},       // fmul f3, f10, f11
{0x0747C, 0xFC6B0072, Why::Enabled},     // fmul f3, f11, f1
{0x074A4, 0xFC600272, Why::Enabled},     // fmul f3, f0, f9
{0x0759C, 0xFC6100F3, Why::Enabled},     // fmul. f3, f1, f3
{0x076FC, 0xEC6D00F2, Why::NoSingle},    // fmuls f3, f13, f3
{0x07880, 0xEC830132, Why::NoSingle},    // fmuls f4, f3, f4
{0x07924, 0xEDA30132, Why::NoSingle},    // fmuls f13, f3, f4
{0x079F0, 0xEC625F72, Why::Refused},     // .long 0xec625f72
{0x07A60, 0xFC694824, Why::NaN, Host::X64},         // fdiv f3, f9, f9
{0x07AA0, 0xFC600024, Why::NaN, Host::X64},         // fdiv f3, f0, f0
{0x07AD8, 0xFC6A5824, Why::NaN, Host::Arm64},       // fdiv f3, f10, f11
{0x07AF8, 0xFC6B0824, Why::Enabled},     // fdiv f3, f11, f1
{0x07B24, 0xFC696824, Why::Enabled},     // fdiv f3, f9, f13
{0x07B50, 0xFC642024, Why::Enabled},     // fdiv f3, f4, f4
{0x07B78, 0xFC610024, Why::Enabled},     // fdiv f3, f1, f0
{0x07C30, 0xFC611825, Why::Enabled},     // fdiv. f3, f1, f3
{0x07D2C, 0xEC7912E4, Why::Refused},     // .long 0xec7912e4
{0x07F04, 0xFC6D48BA, Why::NaN, Host::X64},         // fmadd f3, f13, f2, f9
{0x07F30, 0xFC69083A, Why::NaN, Host::X64},         // fmadd f3, f9, f0, f1
{0x07F48, 0xFC69203A, Why::NaN, Host::X64},         // fmadd f3, f9, f0, f4
{0x07F60, 0xFC69207A, Why::NaN, Host::X64},         // fmadd f3, f9, f1, f4
{0x07F78, 0xFC60227A, Why::NaN, Host::X64},         // fmadd f3, f0, f9, f4
{0x07F90, 0xFC61227A, Why::NaN, Host::X64},         // fmadd f3, f1, f9, f4
{0x0800C, 0xFC6A02FA, Why::NaN},         // fmadd f3, f10, f11, f0
{0x08020, 0xFC6A583A, Why::NaN, Host::Arm64},       // fmadd f3, f10, f0, f11
{0x08034, 0xFC6052FA, Why::NaN},         // fmadd f3, f0, f11, f10
{0x0804C, 0xFC6A1AFA, Why::NaN},         // fmadd f3, f10, f11, f3
{0x0806C, 0xFC6B107A, Why::Enabled},     // fmadd f3, f11, f1, f2
{0x08094, 0xFC600A7A, Why::Enabled},     // fmadd f3, f0, f9, f1
{0x080C0, 0xFC6968BA, Why::Enabled},     // fmadd f3, f9, f2, f13
{0x081E0, 0xFC6110FB, Why::Enabled},     // fmadd. f3, f1, f3, f2
{0x08380, 0xEC6D20FA, Why::NoSingle},    // fmadds f3, f13, f3, f4
{0x0840C, 0xEC81693A, Why::NoSingle},    // fmadds f4, f1, f4, f13
{0x0860C, 0xFC6D68B8, Why::NaN, Host::X64},         // fmsub f3, f13, f2, f13
{0x0863C, 0xFC690838, Why::NaN, Host::X64},         // fmsub f3, f9, f0, f1
{0x08650, 0xFC694838, Why::NaN, Host::X64},         // fmsub f3, f9, f0, f9
{0x08668, 0xFC605B78, Why::NaN},         // fmsub f3, f0, f13, f11
{0x086A4, 0xFC6158B8, Why::NaN},         // fmsub f3, f1, f2, f11
{0x086C8, 0xFC6A02F8, Why::NaN},         // fmsub f3, f10, f11, f0
{0x086DC, 0xFC6A5838, Why::NaN, Host::Arm64},       // fmsub f3, f10, f0, f11
{0x086F0, 0xFC6052F8, Why::NaN},         // fmsub f3, f0, f11, f10
{0x08708, 0xFC6A1AF8, Why::NaN},         // fmsub f3, f10, f11, f3
{0x08728, 0xFC6B1078, Why::Enabled},     // fmsub f3, f11, f1, f2
{0x08750, 0xFC600A78, Why::Enabled},     // fmsub f3, f0, f9, f1
{0x08778, 0xFC6948B8, Why::Enabled},     // fmsub f3, f9, f2, f9
{0x08820, 0xFC6110F9, Why::Enabled},     // fmsub. f3, f1, f3, f2
{0x0891C, 0xEC6D20F8, Why::NoSingle},    // fmsubs f3, f13, f3, f4
{0x089A0, 0xEC812138, Why::NoSingle},    // fmsubs f4, f1, f4, f4
{0x08A6C, 0xEC645138, Why::NaN},         // fmsubs f3, f4, f4, f10
{0x08B74, 0xFC6D48BE, Why::NaN, Host::Arm64},       // fnmadd f3, f13, f2, f9
{0x08BA0, 0xFC69083E, Why::NaN, Host::Arm64},       // fnmadd f3, f9, f0, f1
{0x08BB8, 0xFC69203E, Why::NaN, Host::Arm64},       // fnmadd f3, f9, f0, f4
{0x08BD0, 0xFC605B7E, Why::NaN},         // fnmadd f3, f0, f13, f11
{0x08BE8, 0xFC6A107E, Why::NaN},         // fnmadd f3, f10, f1, f2
{0x08BF8, 0xFC6112FE, Why::NaN},         // fnmadd f3, f1, f11, f2
{0x08C0C, 0xFC6158BE, Why::NaN},         // fnmadd f3, f1, f2, f11
{0x08C24, 0xFC6922BE, Why::NaN},         // fnmadd f3, f9, f10, f4
{0x08C34, 0xFC6A02FE, Why::NaN},         // fnmadd f3, f10, f11, f0
{0x08C48, 0xFC6A583E, Why::NaN},         // fnmadd f3, f10, f0, f11
{0x08C5C, 0xFC6052FE, Why::NaN},         // fnmadd f3, f0, f11, f10
{0x08C74, 0xFC6A1AFE, Why::NaN},         // fnmadd f3, f10, f11, f3
{0x08C94, 0xFC6B107E, Why::Enabled},     // fnmadd f3, f11, f1, f2
{0x08CBC, 0xFC600A7E, Why::Enabled},     // fnmadd f3, f0, f9, f1
{0x08CE8, 0xFC6968BE, Why::Enabled},     // fnmadd f3, f9, f2, f13
{0x08D0C, 0xFC8112FE, Why::NaN},         // fnmadd f4, f1, f11, f2
{0x08D44, 0xFC6112FF, Why::NaN},         // fnmadd. f3, f1, f11, f2
{0x08D90, 0xFC6110FF, Why::Enabled},     // fnmadd. f3, f1, f3, f2
{0x08E98, 0xEC6D20FE, Why::NoSingle},    // fnmadds f3, f13, f3, f4
{0x08F30, 0xEC81693E, Why::NoSingle},    // fnmadds f4, f1, f4, f13
{0x09000, 0xEC64513E, Why::NaN},         // fnmadds f3, f4, f4, f10
{0x09010, 0xEC6112FF, Why::NaN},         // fnmadds. f3, f1, f11, f2
{0x09104, 0xFC6D68BC, Why::NaN, Host::Arm64},       // fnmsub f3, f13, f2, f13
{0x09134, 0xFC69083C, Why::NaN, Host::Arm64},       // fnmsub f3, f9, f0, f1
{0x09148, 0xFC69483C, Why::NaN, Host::Arm64},       // fnmsub f3, f9, f0, f9
{0x09178, 0xFC6A107C, Why::NaN},         // fnmsub f3, f10, f1, f2
{0x09188, 0xFC6112FC, Why::NaN},         // fnmsub f3, f1, f11, f2
{0x091B0, 0xFC694ABC, Why::NaN},         // fnmsub f3, f9, f10, f9
{0x091C0, 0xFC6A02FC, Why::NaN},         // fnmsub f3, f10, f11, f0
{0x091D4, 0xFC6A583C, Why::NaN},         // fnmsub f3, f10, f0, f11
{0x091E8, 0xFC6052FC, Why::NaN},         // fnmsub f3, f0, f11, f10
{0x09200, 0xFC6A1AFC, Why::NaN},         // fnmsub f3, f10, f11, f3
{0x09220, 0xFC6B107C, Why::Enabled},     // fnmsub f3, f11, f1, f2
{0x09248, 0xFC600A7C, Why::Enabled},     // fnmsub f3, f0, f9, f1
{0x09270, 0xFC6948BC, Why::Enabled},     // fnmsub f3, f9, f2, f9
{0x09294, 0xFC8112FC, Why::NaN},         // fnmsub f4, f1, f11, f2
{0x092CC, 0xFC6112FD, Why::NaN},         // fnmsub. f3, f1, f11, f2
{0x09318, 0xFC6110FD, Why::Enabled},     // fnmsub. f3, f1, f3, f2
{0x09418, 0xEC6D20FC, Why::NoSingle},    // fnmsubs f3, f13, f3, f4
{0x094A0, 0xEC81213C, Why::NoSingle},    // fnmsubs f4, f1, f4, f4
{0x09578, 0xEC6112FD, Why::NaN},         // fnmsubs. f3, f1, f11, f2
{0x09888, 0xFC80D01C, Why::Enabled},     // fctiw f4, f26
{0x098A8, 0xFC80E01C, Why::Enabled},     // fctiw f4, f28
{0x098C8, 0xFC80501C, Why::Enabled},     // fctiw f4, f10
{0x098E8, 0xFC80581C, Why::Enabled},     // fctiw f4, f11
{0x09AAC, 0xFC60181D, Why::Enabled},     // fctiw. f3, f3
{0x09C68, 0x7C701026, Why::Refused},     // .long 0x7c701026
{0x09C84, 0x7C780120, Why::Refused},     // .long 0x7c780120
{0x09C98, 0x7C740120, Why::Refused},     // .long 0x7c740120
{0x09E08, 0xEC602830, Why::Enabled},     // fres f3, f5
{0x09E34, 0xEC602030, Why::Enabled},     // fres f3, f4
{0x09EF4, 0xEC601831, Why::Enabled},     // fres. f3, f3
{0x0A34C, 0xFC602834, Why::Enabled},     // frsqrte f3, f5
{0x0A374, 0xFC60D834, Why::Enabled},     // frsqrte f3, f27
{0x0A3A0, 0xFC602034, Why::Enabled},     // frsqrte f3, f4
{0x0A460, 0xFC601835, Why::Enabled},     // frsqrte. f3, f3
{0x0AB20, 0x7C60212D, Why::Reservation}, // stwcx. r3, r0, r4
{0x0BE78, 0xC89F0008, Why::Halves},      // lfd f4, 8(r31)
{0x0BE94, 0x10631C20, Why::NoSingle},    // ps_merge00 f3, f3, f3
{0x0BEC0, 0x10642420, Why::NoSingle},    // ps_merge00 f3, f4, f4
{0x0BF1C, 0x10652C20, Why::Halves},      // ps_merge00 f3, f5, f5
{0x0C1D4, 0x10602090, Why::NoSingle},    // ps_mr f3, f4
{0x0C4FC, 0x10602050, Why::NoSingle},    // ps_neg f3, f4
{0x0C7E0, 0x10602210, Why::NoSingle},    // ps_abs f3, f4
{0x0CB2C, 0x10602110, Why::NoSingle},    // ps_nabs f3, f4
{0x0DB80, 0x1069682A, Why::NaN, Host::X64},         // ps_add f3, f9, f13
{0x0DBD0, 0x106B082A, Why::Enabled},     // ps_add f3, f11, f1
{0x0DC00, 0x106D482A, Why::Enabled},     // ps_add f3, f13, f9
{0x0DCA0, 0x1065682A, Why::Enabled},     // ps_add f3, f5, f13
{0x0DCDC, 0x106D282A, Why::Enabled},     // ps_add f3, f13, f5
{0x0DE2C, 0x1061C2EA, Why::Refused},     // .long 0x1061c2ea
{0x0DE90, 0x1061182B, Why::Enabled},     // ps_add. f3, f1, f3
{0x0DF34, 0x10696814, Why::NaN, Host::X64},         // ps_sum0 f3, f9, f0, f13
{0x0DF84, 0x106B0854, Why::Enabled},     // ps_sum0 f3, f11, f1, f1
{0x0DFB4, 0x106D4814, Why::Enabled},     // ps_sum0 f3, f13, f0, f9
{0x0E044, 0x106D2914, Why::NaN, Host::X64},         // ps_sum0 f3, f13, f4, f5
{0x0E19C, 0x10611895, Why::Enabled},     // ps_sum0. f3, f1, f2, f3
{0x0E240, 0x10696816, Why::NaN, Host::X64},         // ps_sum1 f3, f9, f0, f13
{0x0E290, 0x106B0856, Why::Enabled},     // ps_sum1 f3, f11, f1, f1
{0x0E2C0, 0x106D4816, Why::Enabled},     // ps_sum1 f3, f13, f0, f9
{0x0E350, 0x106D2916, Why::NaN, Host::X64},         // ps_sum1 f3, f13, f4, f5
{0x0E3DC, 0x10612916, Why::NoSingle},    // ps_sum1 f3, f1, f4, f5
{0x0E410, 0x106128D6, Why::NoSingle},    // ps_sum1 f3, f1, f3, f5
{0x0E448, 0x10610916, Why::NoSingle},    // ps_sum1 f3, f1, f4, f1
{0x0E4B0, 0x10611897, Why::Enabled},     // ps_sum1. f3, f1, f2, f3
{0x0E540, 0x10694828, Why::NaN, Host::X64},         // ps_sub f3, f9, f9
{0x0E5A8, 0x106B0828, Why::Enabled},     // ps_sub f3, f11, f1
{0x0E5D8, 0x106D6828, Why::Enabled},     // ps_sub f3, f13, f13
{0x0E684, 0x10656828, Why::Enabled},     // ps_sub f3, f5, f13
{0x0E6C4, 0x106D2828, Why::Enabled},     // ps_sub f3, f13, f5
{0x0E820, 0x107E0AE8, Why::Refused},     // .long 0x107e0ae8
{0x0E884, 0x10611829, Why::Enabled},     // ps_sub. f3, f1, f3
{0x0E980, 0x10690032, Why::NaN, Host::X64},         // ps_mul f3, f9, f0
{0x0E99C, 0x10600372, Why::NaN, Host::X64},         // ps_mul f3, f0, f13
{0x0E9EC, 0x106B0072, Why::Enabled},     // ps_mul f3, f11, f1
{0x0EA18, 0x10600272, Why::Enabled},     // ps_mul f3, f0, f9
{0x0EAB8, 0x10650372, Why::Enabled},     // ps_mul f3, f5, f13
{0x0EAF4, 0x106D0172, Why::Enabled},     // ps_mul f3, f13, f5
{0x0EC74, 0x106D00F2, Why::NoSingle},    // ps_mul f3, f13, f3
{0x0EEC0, 0x106303B2, Why::NoSingle},    // ps_mul f3, f3, f14
{0x0EF94, 0x106D03F2, Why::NoSingle},    // ps_mul f3, f13, f15
{0x0F0D4, 0x10625F32, Why::Refused},     // .long 0x10625f32
{0x0F138, 0x106100F3, Why::Enabled},     // ps_mul. f3, f1, f3
{0x0F1D8, 0x10650358, Why::Enabled},     // ps_muls0 f3, f5, f13
{0x0F208, 0x10645958, Why::Refused},     // .long 0x10645958
{0x0F280, 0x10650359, Why::Enabled},     // ps_muls0. f3, f5, f13
{0x0F328, 0x1065035A, Why::Enabled},     // ps_muls1 f3, f5, f13
{0x0F358, 0x1064595A, Why::Refused},     // .long 0x1064595a
{0x0F3D0, 0x1065035B, Why::Enabled},     // ps_muls1. f3, f5, f13
{0x0F464, 0x10694824, Why::NaN, Host::X64},         // ps_div f3, f9, f9
{0x0F4B0, 0x10600024, Why::NaN, Host::X64},         // ps_div f3, f0, f0
{0x0F500, 0x106B0824, Why::Enabled},     // ps_div f3, f11, f1
{0x0F530, 0x10696824, Why::Enabled},     // ps_div f3, f9, f13
{0x0F560, 0x10642024, Why::Enabled},     // ps_div f3, f4, f4
{0x0F588, 0x10610024, Why::Enabled},     // ps_div f3, f1, f0
{0x0F628, 0x10656824, Why::Enabled},     // ps_div f3, f5, f13
{0x0F664, 0x106D2824, Why::Enabled},     // ps_div f3, f13, f5
{0x0F690, 0x10631824, Why::NaN, Host::X64},         // ps_div f3, f3, f3
{0x0F6BC, 0x10652824, Why::Enabled},     // ps_div f3, f5, f5
{0x0F6F0, 0x10612024, Why::Enabled},     // ps_div f3, f1, f4
{0x0F724, 0x10657024, Why::Enabled},     // ps_div f3, f5, f14
{0x0F820, 0x107812E4, Why::Refused},     // .long 0x107812e4
{0x0F884, 0x10611825, Why::Enabled},     // ps_div. f3, f1, f3
{0x0F9B0, 0x106D48BA, Why::NaN, Host::X64},         // ps_madd f3, f13, f2, f9
{0x0F9E0, 0x1069083A, Why::NaN, Host::X64},         // ps_madd f3, f9, f0, f1
{0x0F9FC, 0x1069203A, Why::NaN, Host::X64},         // ps_madd f3, f9, f0, f4
{0x0FA18, 0x10605B7A, Why::NaN, Host::X64},         // ps_madd f3, f0, f13, f11
{0x0FA9C, 0x106B107A, Why::Enabled},     // ps_madd f3, f11, f1, f2
{0x0FAC8, 0x10600A7A, Why::Enabled},     // ps_madd f3, f0, f9, f1
{0x0FAF8, 0x106968BA, Why::Enabled},     // ps_madd f3, f9, f2, f13
{0x0FC9C, 0x1065237A, Why::Enabled},     // ps_madd f3, f5, f13, f4
{0x0FCDC, 0x106D217A, Why::Enabled},     // ps_madd f3, f13, f5, f4
{0x0FD10, 0x106D48FA, Why::NaN, Host::X64},         // ps_madd f3, f13, f3, f9
{0x0FD60, 0x1063237A, Why::NoSingle, Host::X64},    // ps_madd f3, f3, f13, f4
{0x0FDAC, 0x106D20FA, Why::NoSingle, Host::Arm64},  // ps_madd f3, f13, f3, f4
{0x0FEC4, 0x1061713A, Why::NoSingle},    // ps_madd f3, f1, f4, f14
{0x100CC, 0x106110FB, Why::Enabled},     // ps_madd. f3, f1, f3, f2
{0x1016C, 0x10650B5C, Why::Enabled},     // ps_madds0 f3, f5, f13, f1
{0x101F4, 0x10650B5D, Why::Enabled},     // ps_madds0. f3, f5, f13, f1
{0x1029C, 0x10650B5E, Why::Enabled},     // ps_madds1 f3, f5, f13, f1
{0x10324, 0x10650B5F, Why::Enabled},     // ps_madds1. f3, f5, f13, f1
{0x10454, 0x106D68B8, Why::NaN, Host::X64},         // ps_msub f3, f13, f2, f13
{0x10488, 0x10690838, Why::NaN, Host::X64},         // ps_msub f3, f9, f0, f1
{0x104A0, 0x10694838, Why::NaN, Host::X64},         // ps_msub f3, f9, f0, f9
{0x104BC, 0x10605B78, Why::NaN},         // ps_msub f3, f0, f13, f11
{0x10504, 0x106158B8, Why::NaN},         // ps_msub f3, f1, f2, f11
{0x1053C, 0x106B1078, Why::Enabled},     // ps_msub f3, f11, f1, f2
{0x10568, 0x10600A78, Why::Enabled},     // ps_msub f3, f0, f9, f1
{0x10594, 0x106948B8, Why::Enabled},     // ps_msub f3, f9, f2, f9
{0x10664, 0x10652378, Why::Enabled},     // ps_msub f3, f5, f13, f4
{0x106A4, 0x106D2178, Why::Enabled},     // ps_msub f3, f13, f5, f4
{0x1070C, 0x10632378, Why::NoSingle, Host::X64},    // ps_msub f3, f3, f13, f4
{0x10764, 0x106D20F8, Why::NoSingle, Host::Arm64},  // ps_msub f3, f13, f3, f4
{0x1084C, 0x10612138, Why::NoSingle},    // ps_msub f3, f1, f4, f4
{0x10990, 0x10645138, Why::NaN},         // ps_msub f3, f4, f4, f10
{0x109F4, 0x106110F9, Why::Enabled},     // ps_msub. f3, f1, f3, f2
{0x10B1C, 0x106D48BE, Why::NaN, Host::Arm64},       // ps_nmadd f3, f13, f2, f9
{0x10B4C, 0x1069083E, Why::NaN, Host::Arm64},       // ps_nmadd f3, f9, f0, f1
{0x10B68, 0x1069203E, Why::NaN, Host::Arm64},       // ps_nmadd f3, f9, f0, f4
{0x10B84, 0x10605B7E, Why::NaN},         // ps_nmadd f3, f0, f13, f11
{0x10BA0, 0x106A107E, Why::NaN},         // ps_nmadd f3, f10, f1, f2
{0x10BB4, 0x106112FE, Why::NaN},         // ps_nmadd f3, f1, f11, f2
{0x10BCC, 0x106158BE, Why::NaN},         // ps_nmadd f3, f1, f2, f11
{0x10BE8, 0x106922BE, Why::NaN},         // ps_nmadd f3, f9, f10, f4
{0x10C08, 0x106B107E, Why::Enabled},     // ps_nmadd f3, f11, f1, f2
{0x10C34, 0x10600A7E, Why::Enabled},     // ps_nmadd f3, f0, f9, f1
{0x10C64, 0x106968BE, Why::Enabled},     // ps_nmadd f3, f9, f2, f13
{0x10CC0, 0x106113BE, Why::NaN},         // ps_nmadd f3, f1, f14, f2
{0x10D04, 0x1065693E, Why::NaN},         // ps_nmadd f3, f5, f4, f13
{0x10D3C, 0x1065237E, Why::Enabled},     // ps_nmadd f3, f5, f13, f4
{0x10D7C, 0x106D217E, Why::Enabled},     // ps_nmadd f3, f13, f5, f4
{0x10DD8, 0x1063237E, Why::NoSingle, Host::X64},    // ps_nmadd f3, f3, f13, f4
{0x10E24, 0x106D20FE, Why::NoSingle, Host::Arm64},  // ps_nmadd f3, f13, f3, f4
{0x10F4C, 0x1061713E, Why::NoSingle},    // ps_nmadd f3, f1, f4, f14
{0x110A8, 0x1064513E, Why::NaN},         // ps_nmadd f3, f4, f4, f10
{0x110BC, 0x106112FF, Why::NaN},         // ps_nmadd. f3, f1, f11, f2
{0x1110C, 0x106110FF, Why::Enabled},     // ps_nmadd. f3, f1, f3, f2
{0x11230, 0x106D68BC, Why::NaN, Host::Arm64},       // ps_nmsub f3, f13, f2, f13
{0x11264, 0x1069083C, Why::NaN, Host::Arm64},       // ps_nmsub f3, f9, f0, f1
{0x1127C, 0x1069483C, Why::NaN, Host::Arm64},       // ps_nmsub f3, f9, f0, f9
{0x11298, 0x10605B7C, Why::NaN, Host::X64},         // ps_nmsub f3, f0, f13, f11
{0x112B4, 0x106A107C, Why::NaN},         // ps_nmsub f3, f10, f1, f2
{0x112C8, 0x106112FC, Why::NaN},         // ps_nmsub f3, f1, f11, f2
{0x112F8, 0x10694ABC, Why::NaN},         // ps_nmsub f3, f9, f10, f9
{0x11318, 0x106B107C, Why::Enabled},     // ps_nmsub f3, f11, f1, f2
{0x11344, 0x10600A7C, Why::Enabled},     // ps_nmsub f3, f0, f9, f1
{0x11370, 0x106948BC, Why::Enabled},     // ps_nmsub f3, f9, f2, f9
{0x113C4, 0x106112FC, Why::NaN},         // ps_nmsub f3, f1, f11, f2
{0x11408, 0x1065693C, Why::NaN},         // ps_nmsub f3, f5, f4, f13
{0x11440, 0x1065237C, Why::Enabled},     // ps_nmsub f3, f5, f13, f4
{0x11480, 0x106D217C, Why::Enabled},     // ps_nmsub f3, f13, f5, f4
{0x114E8, 0x1063237C, Why::NoSingle, Host::X64},    // ps_nmsub f3, f3, f13, f4
{0x11540, 0x106D20FC, Why::NoSingle, Host::Arm64},  // ps_nmsub f3, f13, f3, f4
{0x11630, 0x1061213C, Why::NoSingle},    // ps_nmsub f3, f1, f4, f4
{0x11784, 0x106112FD, Why::NaN},         // ps_nmsub. f3, f1, f11, f2
{0x117D4, 0x106110FD, Why::Enabled},     // ps_nmsub. f3, f1, f3, f2
{0x119F0, 0x10602830, Why::Enabled},     // ps_res f3, f5
{0x11A20, 0x10602030, Why::Enabled},     // ps_res f3, f4
{0x11AD0, 0x11C02030, Why::Enabled},     // ps_res f14, f4
{0x11B10, 0x11C02830, Why::Enabled},     // ps_res f14, f5
{0x11B4C, 0x11C06830, Why::Enabled},     // ps_res f14, f13
{0x11B70, 0x106B12F0, Why::Refused},     // .long 0x106b12f0
{0x11BDC, 0x10601831, Why::Enabled},     // ps_res. f3, f3
{0x120FC, 0x10602834, Why::Enabled},     // ps_rsqrte f3, f5
{0x12128, 0x1060D834, Why::Enabled},     // ps_rsqrte f3, f27
{0x12154, 0x10602034, Why::Enabled},     // ps_rsqrte f3, f4
{0x12200, 0x11C02034, Why::Enabled},     // ps_rsqrte f14, f4
{0x12234, 0x11C02834, Why::Enabled},     // ps_rsqrte f14, f5
{0x12268, 0x11C06834, Why::Enabled},     // ps_rsqrte f14, f13
{0x122A8, 0x11A01834, Why::Halves},      // ps_rsqrte f13, f3
{0x12340, 0x11A02034, Why::Halves},      // ps_rsqrte f13, f4
{0x123C0, 0x106BEAF4, Why::Refused},     // .long 0x106beaf4
{0x12434, 0x10601835, Why::Enabled},     // ps_rsqrte. f3, f3
{0, 0, Why::Refused}      // end mark
