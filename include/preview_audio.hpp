#pragma once

// C API of src/preview_audio.c: decodes an Ogg Vorbis song file into
// waveform peaks (buckets per second).
extern "C" {
void* lp_wave_open(const char* path, int bucketsPerSec, int* channelsOut, int* sampleRateOut,
                   int* framesPerBucketOut, long long* totalFramesOut);
int lp_wave_read(void* handle, float* peaksOut, int maxBuckets);
int lp_wave_done(void* handle);
void lp_wave_close(void* handle);
}
