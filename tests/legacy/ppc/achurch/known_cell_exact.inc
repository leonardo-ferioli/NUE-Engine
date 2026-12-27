// {offset, word, reason}, for the routine as guest.cmake assembles and recompiles it for "cell_exact".
{0x00978, 0x44000022, Why::Refused},     // .long 0x44000022
{0x03A74, 0x7C694492, Why::Refused},     // .long 0x7c694492
{0x03BCC, 0x7C694496, Why::Refused},     // .long 0x7c694496
{0x03CAC, 0x7C694412, Why::Refused},     // .long 0x7c694412
{0x03DBC, 0x7C694416, Why::Refused},     // .long 0x7c694416
{0x07F90, 0xFC000000, Why::Status},      // fcmpu cr0, f0, f0
{0x07FC8, 0xFC810000, Why::Status},      // fcmpu cr1, f1, f0
{0x08004, 0xFF820000, Why::Status},      // fcmpu cr7, f2, f0
{0x08040, 0xFF850000, Why::Status},      // fcmpu cr7, f5, f0
{0x0807C, 0xFF802800, Why::Status},      // fcmpu cr7, f0, f5
{0x080B8, 0xFF860000, Why::Status},      // fcmpu cr7, f6, f0
{0x080FC, 0xFF803000, Why::Status},      // fcmpu cr7, f0, f6
{0x08140, 0xFE803000, Why::Status},      // fcmpu cr5, f0, f6
{0x08180, 0xFE800000, Why::Status},      // fcmpu cr5, f0, f0
{0x081C4, 0xFC000040, Why::Status},      // fcmpo cr0, f0, f0
{0x081FC, 0xFC810040, Why::Status},      // fcmpo cr1, f1, f0
{0x08238, 0xFF820040, Why::Status},      // fcmpo cr7, f2, f0
{0x08274, 0xFF850040, Why::Status},      // fcmpo cr7, f5, f0
{0x082B8, 0xFF802840, Why::Status},      // fcmpo cr7, f0, f5
{0x082FC, 0xFF860040, Why::Status},      // fcmpo cr7, f6, f0
{0x08340, 0xFF803040, Why::Status},      // fcmpo cr7, f0, f6
{0x08384, 0xFE803040, Why::Status},      // fcmpo cr5, f0, f6
{0x083C4, 0xFE800040, Why::Status},      // fcmpo cr5, f0, f0
{0x0840C, 0xFF060040, Why::Status},      // fcmpo cr6, f6, f0
{0x08454, 0xFF003040, Why::Status},      // fcmpo cr6, f0, f6
{0x08498, 0xFE003040, Why::Status},      // fcmpo cr4, f0, f6
{0x084D8, 0xFE000040, Why::Status},      // fcmpo cr4, f0, f0
{0x08E74, 0xFC805818, Why::Enabled},     // frsp f4, f11
{0x08ED0, 0xFC605819, Why::Status},      // frsp. f3, f11
{0x08F1C, 0xFC601819, Why::Status},      // frsp. f3, f3
{0x08FE8, 0xFC6B082A, Why::Enabled},     // fadd f3, f11, f1
{0x09014, 0xFC6D482A, Why::Enabled},     // fadd f3, f13, f9
{0x09070, 0xFC61582B, Why::Status},      // fadd. f3, f1, f11
{0x090BC, 0xFC61182B, Why::Status},      // fadd. f3, f1, f3
{0x091B4, 0xEC61582B, Why::Status},      // fadds. f3, f1, f11
{0x0926C, 0xFC6B0828, Why::Enabled},     // fsub f3, f11, f1
{0x09298, 0xFC6D6828, Why::Enabled},     // fsub f3, f13, f13
{0x092F4, 0xFC615829, Why::Status},      // fsub. f3, f1, f11
{0x09340, 0xFC611829, Why::Status},      // fsub. f3, f1, f3
{0x0943C, 0xEC615829, Why::Status},      // fsubs. f3, f1, f11
{0x09554, 0xFC6B0072, Why::Enabled},     // fmul f3, f11, f1
{0x0957C, 0xFC600272, Why::Enabled},     // fmul f3, f0, f9
{0x095D8, 0xFC6102F3, Why::Status},      // fmul. f3, f1, f11
{0x09624, 0xFC6100F3, Why::Status},      // fmul. f3, f1, f3
{0x09794, 0xEC6102F3, Why::Status},      // fmuls. f3, f1, f11
{0x09878, 0xFC6B0824, Why::Enabled},     // fdiv f3, f11, f1
{0x098A4, 0xFC696824, Why::Enabled},     // fdiv f3, f9, f13
{0x098D0, 0xFC642024, Why::Enabled},     // fdiv f3, f4, f4
{0x098F4, 0xFC610024, Why::Enabled},     // fdiv f3, f1, f0
{0x09950, 0xFC615825, Why::Status},      // fdiv. f3, f1, f11
{0x0999C, 0xFC611825, Why::Status},      // fdiv. f3, f1, f3
{0x09AB4, 0xEC615825, Why::Status},      // fdivs. f3, f1, f11
{0x09CA4, 0xFC6B107A, Why::Enabled},     // fmadd f3, f11, f1, f2
{0x09CCC, 0xFC600A7A, Why::Enabled},     // fmadd f3, f0, f9, f1
{0x09CF8, 0xFC6968BA, Why::Enabled},     // fmadd f3, f9, f2, f13
{0x09DC4, 0xFC6112FB, Why::Status},      // fmadd. f3, f1, f11, f2
{0x09E10, 0xFC6110FB, Why::Status},      // fmadd. f3, f1, f3, f2
{0x09F58, 0xEC6112FB, Why::Status},      // fmadds. f3, f1, f11, f2
{0x0A118, 0xFC6B1078, Why::Enabled},     // fmsub f3, f11, f1, f2
{0x0A140, 0xFC600A78, Why::Enabled},     // fmsub f3, f0, f9, f1
{0x0A168, 0xFC6948B8, Why::Enabled},     // fmsub f3, f9, f2, f9
{0x0A1C4, 0xFC6112F9, Why::Status},      // fmsub. f3, f1, f11, f2
{0x0A210, 0xFC6110F9, Why::Status},      // fmsub. f3, f1, f3, f2
{0x0A350, 0xEC6112F9, Why::Status},      // fmsubs. f3, f1, f11, f2
{0x0A514, 0xFC6B107E, Why::Enabled},     // fnmadd f3, f11, f1, f2
{0x0A53C, 0xFC600A7E, Why::Enabled},     // fnmadd f3, f0, f9, f1
{0x0A568, 0xFC6968BE, Why::Enabled},     // fnmadd f3, f9, f2, f13
{0x0A5C4, 0xFC6112FF, Why::Status},      // fnmadd. f3, f1, f11, f2
{0x0A610, 0xFC6110FF, Why::Status},      // fnmadd. f3, f1, f3, f2
{0x0A758, 0xEC6112FF, Why::Status},      // fnmadds. f3, f1, f11, f2
{0x0A914, 0xFC6B107C, Why::Enabled},     // fnmsub f3, f11, f1, f2
{0x0A93C, 0xFC600A7C, Why::Enabled},     // fnmsub f3, f0, f9, f1
{0x0A964, 0xFC6948BC, Why::Enabled},     // fnmsub f3, f9, f2, f9
{0x0A9C0, 0xFC6112FD, Why::Status},      // fnmsub. f3, f1, f11, f2
{0x0AA0C, 0xFC6110FD, Why::Status},      // fnmsub. f3, f1, f3, f2
{0x0AB4C, 0xEC6112FD, Why::Status},      // fnmsubs. f3, f1, f11, f2
{0x0AD54, 0xFC80D65C, Why::Enabled},     // fctid f4, f26
{0x0AD68, 0xFC80F65C, Why::Enabled},     // fctid f4, f30
{0x0AD7C, 0xFC80565C, Why::Enabled},     // fctid f4, f10
{0x0AD90, 0xFC805E5C, Why::Enabled},     // fctid f4, f11
{0x0AE00, 0xFC605E5D, Why::Status},      // fctid. f3, f11
{0x0AE50, 0xFC601E5D, Why::Status},      // fctid. f3, f3
{0x0AEBC, 0xFC605E5F, Why::Status},      // fctidz. f3, f11
{0x0B080, 0xFC80D01C, Why::Enabled},     // fctiw f4, f26
{0x0B094, 0xFC80E01C, Why::Enabled},     // fctiw f4, f28
{0x0B0A8, 0xFC80501C, Why::Enabled},     // fctiw f4, f10
{0x0B0BC, 0xFC80581C, Why::Enabled},     // fctiw f4, f11
{0x0B12C, 0xFC60581D, Why::Status},      // fctiw. f3, f11
{0x0B17C, 0xFC60181D, Why::Status},      // fctiw. f3, f3
{0x0B1E8, 0xFC60581F, Why::Status},      // fctiwz. f3, f11
{0x0B2C8, 0xFC60069D, Why::Status},      // fcfid. f3, f0
{0x0B400, 0xFC60282C, Why::Enabled},     // fsqrt f3, f5
{0x0B428, 0xFC60D82C, Why::Enabled},     // fsqrt f3, f27
{0x0B484, 0xFC60582D, Why::Status},      // fsqrt. f3, f11
{0x0B4D0, 0xFC60182D, Why::Status},      // fsqrt. f3, f3
{0x0B528, 0xEC60582D, Why::Status},      // fsqrts. f3, f11
{0x0B610, 0xEC602830, Why::Enabled},     // fres f3, f5
{0x0B638, 0xEC602030, Why::Enabled},     // fres f3, f4
{0x0B698, 0xEC605831, Why::Status},      // fres. f3, f11
{0x0B6E4, 0xEC601831, Why::Status},      // fres. f3, f3
{0x0B7C8, 0xFC602834, Why::Enabled},     // frsqrte f3, f5
{0x0B7F0, 0xFC60D834, Why::Enabled},     // frsqrte f3, f27
{0x0B818, 0xFC602034, Why::Enabled},     // frsqrte f3, f4
{0x0B878, 0xFC605835, Why::Status},      // frsqrte. f3, f11
{0x0B8C4, 0xFC601835, Why::Status},      // frsqrte. f3, f3
{0x0B990, 0xFC6B102E, Why::Status},      // fsel f3, f11, f0, f2
{0x0B9F4, 0xFC62006F, Why::Status},      // fsel. f3, f2, f1, f0
{0x0BBE8, 0x7C60212D, Why::Reservation}, // stwcx. r3, r0, r4
{0, 0, Why::Refused}      // end mark
