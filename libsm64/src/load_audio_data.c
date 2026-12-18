#include "load_audio_data.h"

#include "decomp/tools/convUtils.h"
#include "decomp/audio/external.h"
#include "decomp/audio/load.h"
#include "decomp/audio/load_dat.h"

#include <string.h>

bool g_is_audio_initialized = false;

extern void load_audio_banks( const uint8_t *rom ) {
    // FIXME: rom_copy purposfully leaks here
    // Only the audio part of the ROM (0x57B720 to the end) is kept: rom_copy points that far before the copy,
    // so the offsets below stay those of the whole ROM.
    enum { AUDIO_START = 0x57B720, AUDIO_END = 0x800000 };
    uint8_t *audio_copy = malloc( AUDIO_END - AUDIO_START );

    memcpy( audio_copy, rom + AUDIO_START, AUDIO_END - AUDIO_START );
    uint8_t *rom_copy = audio_copy - AUDIO_START;

    gSoundDataADSR = parse_seqfile( rom_copy+0x57B720 ); //ctl
    gSoundDataRaw = parse_seqfile( rom_copy+0x593560 ); //tbl
    gMusicData = parse_seqfile( rom_copy+0x7B0860 );
    gBankSetsData = rom_copy+0x7CC621;
    memmove( gBankSetsData+0x45,gBankSetsData+0x45-1,0x5B );
    gBankSetsData[0x45]=0x00;
    ptrs_to_offsets( gSoundDataADSR );

    audio_init();
    sound_init();
    sound_reset( 0 );

    g_is_audio_initialized = true;
}
