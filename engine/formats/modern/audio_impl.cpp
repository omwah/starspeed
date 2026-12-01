// The readers of the recordings' formats (vendored, in third_party), compiled once with their code.

#define DR_WAV_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_MP3_NO_STDIO
#define DR_WAV_NO_STDIO

#include <dr_flac.h>
#include <dr_mp3.h>
#include <dr_wav.h>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <stb_vorbis.c>
