// Decodes a song audio file (Ogg Vorbis: .egg or .ogg) into waveform peaks.
// The game keeps song audio compressed in memory, so AudioClip::GetData fails.
// stb_vorbis (public domain) is used for the file decode.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/stb_vorbis.c"

typedef struct LpWaveDecoder {
    stb_vorbis* vorbis;
    int channels;
    int sample_rate;
    int frames_per_bucket;
    int frames_in_bucket;
    float bucket_peak;
    int done;
    float* temp;
} LpWaveDecoder;

// Opens an audio file and starts a peak scan. Peaks are grouped into
// buckets_per_sec buckets per second of audio.
void* lp_wave_open(const char* path, int buckets_per_sec, int* channels_out, int* sample_rate_out,
                   int* frames_per_bucket_out, long long* total_frames_out) {
    if (!path || buckets_per_sec <= 0) return NULL;

    int error = 0;
    stb_vorbis* vorbis = stb_vorbis_open_filename(path, &error, NULL);
    if (!vorbis) return NULL;

    stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    int channels = info.channels;
    if (channels < 1) {
        stb_vorbis_close(vorbis);
        return NULL;
    }
    if (channels > 2) channels = 2;
    int sample_rate = info.sample_rate;
    if (sample_rate <= 0) {
        stb_vorbis_close(vorbis);
        return NULL;
    }
    int frames_per_bucket = sample_rate / buckets_per_sec;
    if (frames_per_bucket < 1) frames_per_bucket = 1;

    long long total = stb_vorbis_stream_length_in_samples64(vorbis);
    if (total < 0) total = 0;

    LpWaveDecoder* d = (LpWaveDecoder*)calloc(1, sizeof(LpWaveDecoder));
    if (!d) {
        stb_vorbis_close(vorbis);
        return NULL;
    }
    d->vorbis = vorbis;
    d->channels = channels;
    d->sample_rate = sample_rate;
    d->frames_per_bucket = frames_per_bucket;
    d->temp = (float*)malloc(sizeof(float) * (size_t)frames_per_bucket * (size_t)channels);
    if (!d->temp) {
        stb_vorbis_close(vorbis);
        free(d);
        return NULL;
    }

    if (channels_out) *channels_out = channels;
    if (sample_rate_out) *sample_rate_out = sample_rate;
    if (frames_per_bucket_out) *frames_per_bucket_out = frames_per_bucket;
    if (total_frames_out) *total_frames_out = total;
    return d;
}

// Reads up to max_buckets new peak values into peaks_out.
// Returns the number of peaks written.
int lp_wave_read(void* handle, float* peaks_out, int max_buckets) {
    LpWaveDecoder* d = (LpWaveDecoder*)handle;
    if (!d || !peaks_out || max_buckets <= 0) return 0;

    int count = 0;
    while (count < max_buckets && !d->done) {
        int need = d->frames_per_bucket - d->frames_in_bucket;
        int got = stb_vorbis_get_samples_float_interleaved(d->vorbis, d->channels, d->temp, need * d->channels);
        if (got <= 0) {
            d->done = 1;
            if (d->frames_in_bucket > 0) {
                peaks_out[count++] = d->bucket_peak;
                d->frames_in_bucket = 0;
                d->bucket_peak = 0.0f;
            }
            break;
        }
        int total = got * d->channels;
        float peak = d->bucket_peak;
        for (int i = 0; i < total; ++i) {
            float v = d->temp[i];
            if (v < 0.0f) v = -v;
            if (v > peak) peak = v;
        }
        d->bucket_peak = peak;
        d->frames_in_bucket += got;
        if (d->frames_in_bucket >= d->frames_per_bucket) {
            peaks_out[count++] = d->bucket_peak;
            d->frames_in_bucket = 0;
            d->bucket_peak = 0.0f;
        }
    }
    return count;
}

// True when the end of the audio stream was reached.
int lp_wave_done(void* handle) {
    LpWaveDecoder* d = (LpWaveDecoder*)handle;
    return d ? d->done : 1;
}

void lp_wave_close(void* handle) {
    LpWaveDecoder* d = (LpWaveDecoder*)handle;
    if (!d) return;
    if (d->vorbis) stb_vorbis_close(d->vorbis);
    free(d->temp);
    free(d);
}
