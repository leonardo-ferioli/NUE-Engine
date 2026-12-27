# The test of both FLAC decoders in one program needs NUE's audio module, which the module chd does not.
set(NUE_TEST_LINK_beside_audio nue_audio)
