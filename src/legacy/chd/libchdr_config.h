/* How libchdr is built here. Read before anything else in each of its files (third_party/CMakeLists.txt) and by the two files of NUE that call it (hunks.cpp, sector.cpp). Definitions only: some of the files set
   what they want of the system's headers in their first lines.

   Its names are C names, and common ones: the tables of a program have one bitstream_read, whoever wrote it. So those that do not begin with chd_ get a prefix. LZMA's have one already
   (deps/lzma-26.02/include/LzmaDec.h). dr_flac is in nue::audio too, in another version, so here it is visible to nobody but the file that includes it. Of Zstandard there is no other copy in the repository or in what
   it builds, and its names stay. */
#ifndef NUE_LEGACY_CHD_LIBCHDR_CONFIG_H
#define NUE_LEGACY_CHD_LIBCHDR_CONFIG_H

/* The repository's zlib in place of miniz: see README.md. */
#define CHDR_SYSTEM_ZLIB

/* Whole sectors with their error codes and the subcode, which the checksum of a hunk covers; and the checksum compared. */
#define WANT_RAW_DATA_SECTOR 1
#define WANT_SUBCODE 1
#define VERIFY_BLOCK_CRC 1

/* Nothing is exported from a program that links the module. */
#define CHD_EXPORT
#define ZSTDLIB_VISIBLE ZSTDLIB_HIDDEN
#define ZSTDERRORLIB_VISIBLE ZSTDERRORLIB_HIDDEN

#define DRFLAC_API static
#define DRFLAC_PRIVATE static

#define create_bitstream nue_chd_create_bitstream
#define bitstream_overflow nue_chd_bitstream_overflow
#define bitstream_peek nue_chd_bitstream_peek
#define bitstream_remove nue_chd_bitstream_remove
#define bitstream_read nue_chd_bitstream_read
#define bitstream_read_offset nue_chd_bitstream_read_offset
#define bitstream_position_bits nue_chd_bitstream_position_bits
#define bitstream_seek_bits nue_chd_bitstream_seek_bits
#define bitstream_flush nue_chd_bitstream_flush

#define create_huffman_decoder nue_chd_create_huffman_decoder
#define delete_huffman_decoder nue_chd_delete_huffman_decoder
#define huffman_decode_one nue_chd_huffman_decode_one
#define huffman_import_tree_rle nue_chd_huffman_import_tree_rle
#define huffman_import_tree_huffman nue_chd_huffman_import_tree_huffman
#define huffman_compute_tree_from_histo nue_chd_huffman_compute_tree_from_histo
#define huffman_build_tree nue_chd_huffman_build_tree
#define huffman_assign_canonical_codes nue_chd_huffman_assign_canonical_codes
#define huffman_build_lookup_table nue_chd_huffman_build_lookup_table

#define ecc_compute_bytes nue_chd_ecc_compute_bytes
#define ecc_verify nue_chd_ecc_verify
#define ecc_generate nue_chd_ecc_generate
#define ecc_clear nue_chd_ecc_clear

#define flac_decoder_init nue_chd_flac_decoder_init
#define flac_decoder_free nue_chd_flac_decoder_free
#define flac_decoder_reset nue_chd_flac_decoder_reset
#define flac_decoder_decode_interleaved nue_chd_flac_decoder_decode_interleaved
#define flac_decoder_finish nue_chd_flac_decoder_finish
#define flac_decoder_detect_native_endian nue_chd_flac_decoder_detect_native_endian

#define cd_codec_decompress nue_chd_cd_codec_decompress
#define avhuff_codec_init nue_chd_avhuff_codec_init
#define avhuff_codec_free nue_chd_avhuff_codec_free
#define avhuff_codec_decompress nue_chd_avhuff_codec_decompress
#define cdfl_codec_init nue_chd_cdfl_codec_init
#define cdfl_codec_free nue_chd_cdfl_codec_free
#define cdfl_codec_decompress nue_chd_cdfl_codec_decompress
#define cdlz_codec_init nue_chd_cdlz_codec_init
#define cdlz_codec_free nue_chd_cdlz_codec_free
#define cdlz_codec_decompress nue_chd_cdlz_codec_decompress
#define cdzl_codec_init nue_chd_cdzl_codec_init
#define cdzl_codec_free nue_chd_cdzl_codec_free
#define cdzl_codec_decompress nue_chd_cdzl_codec_decompress
#define cdzs_codec_init nue_chd_cdzs_codec_init
#define cdzs_codec_free nue_chd_cdzs_codec_free
#define cdzs_codec_decompress nue_chd_cdzs_codec_decompress
#define flac_codec_init nue_chd_flac_codec_init
#define flac_codec_free nue_chd_flac_codec_free
#define flac_codec_decompress nue_chd_flac_codec_decompress
#define huff_codec_init nue_chd_huff_codec_init
#define huff_codec_free nue_chd_huff_codec_free
#define huff_codec_decompress nue_chd_huff_codec_decompress
#define lzma_codec_init nue_chd_lzma_codec_init
#define lzma_codec_free nue_chd_lzma_codec_free
#define lzma_codec_decompress nue_chd_lzma_codec_decompress
#define zlib_codec_init nue_chd_zlib_codec_init
#define zlib_codec_free nue_chd_zlib_codec_free
#define zlib_codec_decompress nue_chd_zlib_codec_decompress
#define zstd_codec_init nue_chd_zstd_codec_init
#define zstd_codec_free nue_chd_zstd_codec_free
#define zstd_codec_decompress nue_chd_zstd_codec_decompress

#endif
