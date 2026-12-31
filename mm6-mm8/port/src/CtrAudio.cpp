#include "CtrSprites.h"
#include "CtrAudio.h"

#include <3ds.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <list>
#include <utility>
#include <vector>

#include <zlib.h>

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#pragma GCC push_options
#pragma GCC optimize("O2")
#include "minimp3.h"
#pragma GCC pop_options

#include "Library/Logger/Logger.h"

float ctrMusicFrom = 0; // For the next track: seconds that are left out at its beginning.
static float musicShare = 1;

namespace {
constexpr int MUSIC_CHANNEL = 0;
constexpr int FIRST_CHANNEL = 1;
constexpr int CHANNEL_COUNT = 22; // The last two are for videos.
constexpr int MAX_LOOPS = 10; // Channels for the sounds of fountains, fires and the like.
constexpr size_t CACHE_BYTES = 2560 * 1024;
constexpr float SILENCE = 0.03f;

bool ready = false;
CtrAudioStats stats;
struct { float x = 0, y = 0, z = 0, yaw = 0; } listener;

//
// Effects.
//

/** A file that is unpacked as far as it is needed. What's broken in it ends up as zeros. */
class Wav {
 public:
    Wav(Blob file, size_t unpackedSize) : _file(std::move(file)), size(unpackedSize ? unpackedSize : _file.size()) {
        if (!unpackedSize) {
            data = static_cast<const uint8_t *>(_file.data());
            _have = size;
            return;
        }
        _memory = static_cast<uint8_t *>(calloc(size, 1));
        if (!_memory) { size = 0; return; }
        data = _memory;
        _stream.next_in = static_cast<Bytef *>(const_cast<void *>(_file.data())); _stream.avail_in = _file.size();
        _stream.next_out = _memory;
        _open = inflateInit(&_stream) == Z_OK;
        if (!_open) _have = size;
    }
    ~Wav() { finish(); free(_memory); }
    Wav(const Wav &) = delete;

    void need(size_t bytes) {
        bytes = std::min(bytes, size);
        if (bytes <= _have) return;
        _stream.avail_out = std::min(size, std::max(bytes, _have + 1024)) - _have;
        const int result = inflate(&_stream, Z_SYNC_FLUSH);
        _have = _stream.next_out - _memory;
        if (result != Z_OK || _stream.avail_out) { finish(); _have = size; }
        else if (_have == size) finish();
    }

 private:
    void finish() {
        if (std::exchange(_open, false)) inflateEnd(&_stream);
        _file = Blob();
    }

    Blob _file;
    uint8_t *_memory = nullptr;
    size_t _have = 0;
    z_stream _stream = {};
    bool _open = false;

 public:
    const uint8_t *data = nullptr;
    size_t size = 0;
};

struct Pcm {
    int16_t *data = nullptr;
    size_t bytes = 0;
    int samples = 0; // Per channel.
    int channels = 1;
    int rate = 22050;

    // Compressed sounds are unpacked a bit at a time while they already play.
    struct {
        std::shared_ptr<Wav> file;
        size_t from = 0, size = 0;
        int format = 0, align = 0, perBlock = 0, coefCount = 0;
        int16_t coefs[32][2] = {};
    } packed;
    int done = 0; // Samples that are ready.
    uint64_t since = 0;

    ~Pcm();
    void unpack(int until);
};
std::vector<Pcm *> unfinished;

Pcm::~Pcm() {
    std::erase(unfinished, this);
    linearFree(data);
    stats.cachedBytes -= bytes;
}
using PPcm = std::shared_ptr<Pcm>;

template<class T> T get(const uint8_t *p) { T result; memcpy(&result, p, sizeof(T)); return result; }
int16_t clip(int value) { return std::clamp(value, -32768, 32767); }

#pragma GCC push_options
#pragma GCC optimize("O2")
void decodeMs(const uint8_t *p, size_t size, int channels, int perBlock, const int16_t (*coefs)[2], int coefCount, int16_t *out, int samples) {
    static constexpr int adapt[16] = {230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230};
    size_t head = 7 * channels;
    if (size < head) return;
    int c1[2] = {}, c2[2] = {}, delta[2] = {}, s1[2] = {}, s2[2] = {};
    for (int c = 0; c < channels; c++) {
        int predictor = std::min<int>(p[c], coefCount - 1);
        c1[c] = coefs[predictor][0]; c2[c] = coefs[predictor][1];
        delta[c] = get<int16_t>(p + channels + c * 2);
        s1[c] = get<int16_t>(p + channels * 3 + c * 2);
        s2[c] = get<int16_t>(p + channels * 5 + c * 2);
        if (samples > 0) out[c] = s2[c];
        if (samples > 1) out[channels + c] = s1[c];
    }
    int total = std::min(perBlock, samples) * channels;
    if (channels == 1) { // Nearly all of them.
        const int k1 = c1[0], k2 = c2[0];
        int a = s1[0], b = s2[0], d = delta[0];
        auto next = [&](int nibble) {
            const int value = clip(((a * k1 + b * k2) >> 8) + ((nibble ^ 8) - 8) * d);
            b = a; a = value;
            d = std::max(16, d * adapt[nibble] >> 8);
            return value;
        };
        const uint8_t *from = p + head, *end = p + size;
        int16_t *to = out + 2, *stop = out + total;
        for (; from < end && to + 1 < stop; from++) { *to++ = next(*from >> 4); *to++ = next(*from & 15); }
        if (from < end && to < stop) *to = next(*from >> 4);
        return;
    }
    for (int i = 2 * channels; i < total; i++) {
        size_t at = head + (i - 2 * channels) / 2;
        if (at >= size) break;
        int nibble = i & 1 ? p[at] & 15 : p[at] >> 4, c = channels == 2 ? i & 1 : 0; // The start is always at an even index.
        int predicted = (s1[c] * c1[c] + s2[c] * c2[c]) >> 8;
        int16_t value = clip(predicted + (nibble >= 8 ? nibble - 16 : nibble) * delta[c]);
        s2[c] = s1[c]; s1[c] = value; out[i] = value;
        delta[c] = std::max(16, delta[c] * adapt[nibble] >> 8);
    }
}

void decodeIma(const uint8_t *p, size_t size, int channels, int perBlock, int16_t *out, int samples) {
    static constexpr int index[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    static constexpr int16_t steps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    if (size < size_t(4 * channels)) return;
    samples = std::min(samples, perBlock);
    if (channels == 1 && samples > 0) { // All of those in the games.
        int value = get<int16_t>(p), step = p[2] > 88 ? 88 : p[2];
        *out++ = value;
        const uint8_t *from = p + 4, *end = p + size;
        const auto next = [&](int nibble) __attribute__((always_inline)) {
            const int s = steps[step];
            int diff = s >> 3;
            if (nibble & 1) diff += s >> 2;
            if (nibble & 2) diff += s >> 1;
            if (nibble & 4) diff += s;
            value = nibble & 8 ? value - diff : value + diff;
            if (value != int16_t(value)) value = value < 0 ? -32768 : 32767;
            step += index[nibble & 7];
            if (unsigned(step) > 88) step = step < 0 ? 0 : 88;
            *out++ = value;
        };
        for (int left = samples - 1; left > 0 && from < end; left -= 2) {
            const int both = *from++;
            next(both & 15);
            if (left > 1) next(both >> 4);
        }
        return;
    }
    for (int c = 0; c < channels; c++) {
        int value = get<int16_t>(p + c * 4), step = std::min<int>(p[c * 4 + 2], 88);
        if (samples > 0) out[c] = value;
        for (int i = 1; i < samples; i++) {
            int n = i - 1;
            size_t at = 4 * channels + n / 8 * 4 * channels + c * 4 + n % 8 / 2; // Eight samples per channel at a time.
            if (at >= size) break;
            int nibble = n & 1 ? p[at] >> 4 : p[at] & 15, s = steps[step];
            int diff = (s >> 3) + (nibble & 1 ? s >> 2 : 0) + (nibble & 2 ? s >> 1 : 0) + (nibble & 4 ? s : 0);
            value = clip(value + (nibble & 8 ? -diff : diff));
            step = std::clamp(step + index[nibble & 7], 0, 88);
            out[i * channels + c] = value;
        }
    }
}

#pragma GCC pop_options

constexpr float HEAD_START = 0.1f; // Seconds that are unpacked before a sound starts.
constexpr int UNPACK_SAMPLES = 2500; // Per picture, for all sounds.

void Pcm::unpack(int until) {
    until = std::min(until, samples);
    const int first = done;
    if (packed.format == 1 && done < until) {
        packed.file->need(packed.from + size_t(until) * packed.align);
        const uint8_t *from = packed.file->data + packed.from;
        if (packed.align == channels * 2) memcpy(data + done * channels, from + done * packed.align, size_t(until - done) * packed.align);
        else for (int i = done * channels; i < until * channels; i++) data[i] = (from[i] - 128) * 256;
        done = until;
    }
    while (done < until) {
        const size_t block = done / packed.perBlock, at = block * packed.align;
        if (at >= packed.size) { done = samples; break; } // The rest is silence.
        const size_t length = std::min<size_t>(packed.align, packed.size - at);
        const int left = samples - done;
        packed.file->need(packed.from + at + length);
        const uint8_t *from = packed.file->data + packed.from + at;
        int16_t *to = data + done * channels;
        if (packed.format == 2) decodeMs(from, length, channels, packed.perBlock, packed.coefs, packed.coefCount, to, left);
        else decodeIma(from, length, channels, packed.perBlock, to, left);
        done += std::min(packed.perBlock, left);
    }
    if (done > first) DSP_FlushDataCache(data + first * channels, (done - first) * channels * 2);
    if (done >= samples) packed.file = nullptr;
}

/** Stays ahead of what is heard, also after a long picture. */
void unpackMore() {
    if (unfinished.empty()) return;
    const uint64_t now = svcGetSystemTick();
    const int share = UNPACK_SAMPLES / unfinished.size();
    for (Pcm *pcm : unfinished) {
        const float played = float(now - pcm->since) / SYSCLOCK_ARM11;
        pcm->unpack(std::max(pcm->done + share, int(std::min(played + HEAD_START, 600.0f) * pcm->rate)));
    }
    std::erase_if(unfinished, [](Pcm *pcm) { return pcm->done >= pcm->samples; });
}

PPcm decodeWav(const std::shared_ptr<Wav> &wav) {
    const uint8_t *p = wav->data;
    const size_t size = wav->size;
    wav->need(256); // More than enough for what comes before the samples, usually.
    if (size < 12 || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0) return nullptr;
    const uint8_t *fmt = nullptr, *data = nullptr;
    size_t fmtSize = 0, dataSize = 0, frames = 0;
    for (size_t at = 12; at + 8 <= size;) {
        wav->need(at + 8);
        size_t length = std::min<size_t>(get<uint32_t>(p + at + 4), size - at - 8);
        if (memcmp(p + at, "data", 4)) wav->need(at + 8 + length);
        const uint8_t *body = p + at + 8;
        if (!memcmp(p + at, "fmt ", 4)) fmt = body, fmtSize = length;
        else if (!memcmp(p + at, "fact", 4) && length >= 4) frames = get<uint32_t>(body);
        else if (!memcmp(p + at, "data", 4)) { data = body; dataSize = length; break; }
        at += 8 + length + (length & 1);
    }
    if (!fmt || fmtSize < 16 || !data) return nullptr;
    int format = get<uint16_t>(fmt), channels = get<uint16_t>(fmt + 2), rate = get<uint32_t>(fmt + 4), align = get<uint16_t>(fmt + 12), bits = get<uint16_t>(fmt + 14);
    if (channels < 1 || channels > 2 || rate < 1000 || align < 1) return nullptr;

    int perBlock = 1;
    if (format == 1 && (bits == 8 || bits == 16)) {
        frames = dataSize / (channels * bits / 8);
    } else if ((format == 2 && fmtSize >= 22) || format == 0x11) {
        if (align < (format == 2 ? 7 : 4) * channels) return nullptr;
        perBlock = format == 2 ? (align - 7 * channels) * 2 / channels + 2 : (align - 4 * channels) * 2 / channels + 1;
        size_t rest = dataSize % align, head = (format == 2 ? 7 : 4) * channels;
        size_t most = dataSize / align * perBlock + (rest > head ? (rest - head) * 2 / channels + 1 : 0);
        frames = frames ? std::min(frames, most) : most;
    } else {
        return nullptr;
    }
    if (!frames) return nullptr;

    PPcm pcm = std::make_shared<Pcm>();
    size_t bytes = frames * channels * 2;
    pcm->data = static_cast<int16_t *>(linearAlloc(bytes));
    if (!pcm->data) return nullptr;
    pcm->bytes = bytes; pcm->samples = frames; pcm->channels = channels; pcm->rate = rate;
    stats.cachedBytes += bytes;
    auto &packed = pcm->packed;
    if (format == 2) {
        packed.coefCount = std::min<int>({get<uint16_t>(fmt + 20), 32, int(fmtSize - 22) / 4});
        if (packed.coefCount < 1) return nullptr;
        memcpy(packed.coefs, fmt + 22, packed.coefCount * 4);
    }
    memset(pcm->data, 0, bytes);
    packed.file = wav;
    packed.from = data - p; packed.size = dataSize; packed.format = format; packed.align = format == 1 ? channels * bits / 8 : align; packed.perBlock = perBlock;
    pcm->since = svcGetSystemTick();
    DSP_FlushDataCache(pcm->data, bytes);
    pcm->unpack(rate * HEAD_START);
    if (pcm->done < pcm->samples) unfinished.push_back(pcm.get());
    return pcm;
}

class CtrSound;
std::list<CtrSound *> cache; // Those with samples in memory, most recently used first.

class CtrSound : public IAudioDataSource {
 public:
    explicit CtrSound(std::function<Blob(size_t *)> load) : _load(std::move(load)) {}
    virtual ~CtrSound() { Close(); }

    virtual bool Open() override {
        if (_pcm) {
            cache.splice(cache.begin(), cache, _place);
            return true;
        }
        if (_broken) return false;
        // Make room first. Whatever is still playing stays in memory until it's done.
        while (stats.cachedBytes > CACHE_BYTES && !cache.empty()) cache.back()->Close();
        size_t unpackedSize = 0;
        Blob blob = _load(&unpackedSize);
        std::shared_ptr<Wav> wav = blob ? std::make_shared<Wav>(std::move(blob), unpackedSize) : nullptr;
        _pcm = wav ? decodeWav(wav) : nullptr;
        if (!_pcm && !cache.empty()) { // Might just have been short on memory.
            while (!cache.empty()) cache.back()->Close();
            _pcm = wav ? decodeWav(wav) : nullptr;
        }
        if (!_pcm) {
            _broken = true;
            return false;
        }
        cache.push_front(this);
        _place = cache.begin();
        _rate = _pcm->rate; _channels = _pcm->channels; _duration = float(_pcm->samples) / _pcm->rate;
        return true;
    }

    virtual void Close() override {
        if (!_pcm) return;
        cache.erase(_place);
        _pcm.reset();
    }

    virtual size_t GetSampleRate() override { return _rate; }
    virtual size_t GetChannelCount() override { return _channels; }
    virtual Blob GetNextBuffer() override { return Blob(); }
    virtual float GetDuration() override { return _duration > 0 || Open() ? _duration : 0; }

    const PPcm &pcm() const { return _pcm; }

 private:
    std::function<Blob(size_t *)> _load;
    PPcm _pcm;
    std::list<CtrSound *>::iterator _place;
    int _rate = 0, _channels = 0;
    float _duration = 0;
    bool _broken = false;
};

class CtrSample;
std::vector<CtrSample *> samples;
CtrSample *owners[CHANNEL_COUNT] = {};

class CtrSample : public IAudioSample {
 public:
    CtrSample() { samples.push_back(this); }
    virtual ~CtrSample() { release(); std::erase(samples, this); }

    virtual bool Open(PAudioDataSource source) override {
        release();
        _source = std::static_pointer_cast<CtrSound>(source);
        return ready && _source && _source->Open();
    }

    virtual bool IsValid() override { return _source != nullptr; }

    virtual bool IsStopped() override {
        if (_state == PLAYING && _channel >= 0 && _wave.status == NDSP_WBUF_DONE) {
            release();
            _state = STOPPED;
        }
        return _state == STOPPED;
    }

    virtual bool Play(bool loop, bool positioned) override {
        if (!_source) return false;
        _loop = loop; _positioned = positioned; _state = PLAYING; _paused = false;
        measure();
        // Looping sounds wait for `assign`, there can be many more of them than channels.
        if (!_loop && !start()) _state = STOPPED;
        return true;
    }

    virtual bool Stop() override { release(); _state = STOPPED; return true; }
    virtual bool Pause() override { return setPaused(true); }
    virtual bool Resume() override { return setPaused(false); }
    virtual bool SetVolume(float volume) override { _volume = volume; mix(); return true; }
    virtual bool SetPosition(float x, float y, float z, float) override { _x = x; _y = y; _z = z; mix(); return true; }

    bool isLooping() const { return _loop && _state == PLAYING; }
    bool isLoud() const { return _gain * _volume > SILENCE; }
    float loudness() const { return _gain * _volume * (_channel >= 0 ? 1.2f : 1.0f); } // Don't switch back and forth.

    void mix() {
        measure();
        if (_channel < 0) return;
        float volumes[12] = {};
        volumes[0] = _volume * _gain * std::min(1.0f, 1.0f - _pan * 0.8f);
        volumes[1] = _volume * _gain * std::min(1.0f, 1.0f + _pan * 0.8f);
        ndspChnSetMix(_channel, volumes);
    }

    bool start() {
        if (_channel >= 0) return true;
        if (!_source->Open()) return false; // Could have been dropped from the cache.
        _pcm = _source->pcm();
        for (int i = FIRST_CHANNEL; i < CHANNEL_COUNT && _channel < 0; i++) {
            if (owners[i]) owners[i]->IsStopped(); // Frees the channel if so.
            if (!owners[i]) _channel = i;
        }
        if (_channel < 0) { _pcm.reset(); return false; }
        owners[_channel] = this;
        ndspChnReset(_channel);
        ndspChnSetInterp(_channel, NDSP_INTERP_LINEAR);
        ndspChnSetFormat(_channel, _pcm->channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
        ndspChnSetRate(_channel, _pcm->rate);
        mix();
        _wave = {};
        _wave.data_pcm16 = _pcm->data;
        _wave.nsamples = _pcm->samples;
        _wave.looping = _loop;
        ndspChnSetPaused(_channel, _paused);
        ndspChnWaveBufAdd(_channel, &_wave);
        return true;
    }

    void release() {
        if (_channel >= 0) {
            ndspChnReset(_channel); // Also drops the buffer.
            owners[_channel] = nullptr;
            _channel = -1;
        }
        _pcm.reset();
    }

 private:
    enum State { FRESH, PLAYING, STOPPED };

    bool setPaused(bool paused) {
        if (_state != PLAYING || _paused == paused) return false;
        _paused = paused;
        if (_channel >= 0) ndspChnSetPaused(_channel, paused);
        return true;
    }

    void measure() {
        _gain = 1; _pan = 0;
        if (!_positioned) return;
        float dx = _x - listener.x, dy = _y - listener.y, dz = _z - listener.z, distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance > 300) _gain = 300 / (300 + 1.5f * (distance - 300)); // Same falloff as on the PC.
        if (distance > 1) _pan = (dx * std::sin(listener.yaw) - dy * std::cos(listener.yaw)) / distance * std::min(1.0f, distance / 300);
    }

    std::shared_ptr<CtrSound> _source;
    PPcm _pcm; // Keeps the samples alive while the DSP reads them.
    ndspWaveBuf _wave = {};
    State _state = FRESH;
    int _channel = -1;
    bool _loop = false, _positioned = false, _paused = false;
    float _volume = 1, _gain = 1, _pan = 0, _x = 0, _y = 0, _z = 0;
};

/** Moves panning along with the party, and gives channels to the loudest of the looping sounds. */
void update() {
    static std::vector<CtrSample *> loops;
    loops.clear();
    for (CtrSample *sample : samples) {
        sample->mix();
        if (sample->isLooping()) loops.push_back(sample);
    }
    std::ranges::sort(loops, [](CtrSample *a, CtrSample *b) { return a->loudness() > b->loudness(); });
    for (size_t i = 0; i < loops.size(); i++)
        if (i >= MAX_LOOPS || !loops[i]->isLoud()) loops[i]->release();
    for (size_t i = 0; i < loops.size() && i < MAX_LOOPS; i++)
        if (loops[i]->isLoud()) loops[i]->start();
    stats.channels = std::count_if(std::begin(owners), std::end(owners), [](CtrSample *owner) { return owner; });
}

//
// Music.
//

class CtrTrack;
std::vector<CtrTrack *> tracks;
CtrTrack *decoding = nullptr; // By the thread of the other core.
LightLock musicLock = 1; // Free.

class CtrTrack : public IAudioTrack {
 public:
    explicit CtrTrack(Blob mp3) : _file(std::move(mp3)), _from(std::exchange(ctrMusicFrom, 0)) { musicShare = 1; tracks.push_back(this); }
    virtual ~CtrTrack() { close(); std::erase(tracks, this); }

    virtual bool Open(PAudioDataSource) override { return false; }
    virtual bool IsValid() override { return isPlaying(); }

    virtual bool Play() override {
        if (isPlaying()) {
            ndspChnSetPaused(MUSIC_CHANNEL, false);
            return true;
        }
        if (!ready || !_file || _closed) return false;
        _pcm = static_cast<int16_t *>(linearAlloc(BUFFERS * BUFFER_SAMPLES * 4));
        if (!_pcm) return false;
        memset(_pcm, 0, BUFFERS * BUFFER_SAMPLES * 4);
        ndspChnReset(MUSIC_CHANNEL);
        ndspChnSetInterp(MUSIC_CHANNEL, NDSP_INTERP_LINEAR);
        SetVolume(_volume);
        _stop = false;
        // The system core has time to spare that the game can't use otherwise.
        if (ctrSprites::startWorker()) {
            LightLock_Lock(&musicLock);
            stats.musicCore = 1;
            begin();
            _shared = true; decoding = this;
            LightLock_Unlock(&musicLock);
            ctrSprites::alsoDoes = &decodeSome;
            return true;
        }
        stats.musicCore = 0;
        _thread = threadCreate(&CtrTrack::run, this, 40 * 1024, 0x2F, 0, false);
        return _thread != nullptr;
    }

    virtual bool Stop() override { close(); return true; }
    virtual bool Pause() override { if (isPlaying()) ndspChnSetPaused(MUSIC_CHANNEL, true); return isPlaying(); }
    virtual bool Resume() override { return Play(); }
    virtual float GetVolume() override { return _volume; }
    virtual bool SetVolume(float volume) override {
        _volume = volume;
        float volumes[12] = {volume * musicShare, volume * musicShare};
        ndspChnSetMix(MUSIC_CHANNEL, volumes);
        return true;
    }

 private:
    static constexpr int BUFFERS = 6;
    static constexpr int BUFFER_SAMPLES = 1152 * 4; // About a tenth of a second.
    static constexpr size_t CHUNK = 16 * 1024;

    void close() {
        _closed = true;
        if (_shared) {
            LightLock_Lock(&musicLock); // Whatever it does right now takes a few milliseconds.
            if (decoding == this) decoding = nullptr;
            _shared = false;
            LightLock_Unlock(&musicLock);
            ndspChnReset(MUSIC_CHANNEL);
        }
        if (_thread) {
            _stop = true;
            threadJoin(_thread, U64_MAX);
            threadFree(_thread);
            _thread = nullptr;
            ndspChnReset(MUSIC_CHANNEL);
        }
        linearFree(_pcm);
        _pcm = nullptr;
    }

    static void run(void *self) { static_cast<CtrTrack *>(self)->loop(); }

    void refill() {
        if (_have - _at >= 4096 && _have) return;
        memmove(_input, _input + _at, _have - _at);
        _have -= _at; _at = 0;
        size_t count = std::min(CHUNK - _have, _file.size() - _position);
        if (!count) return;
        try {
            Blob part = _file.subBlob(_position, count);
            memcpy(_input + _have, part.data(), count);
        } catch (const std::exception &) {
            _position = _file.size(); // Card trouble or no memory. Start over later on.
            return;
        }
        _position += count; _have += count;
    }

    /** @return Samples decoded, 0 at the end of the file. */
    int frame(int16_t *out) {
        for (int tries = 0; tries < 200; tries++) {
            refill();
            if (_at == _have) return 0;
            mp3dec_frame_info_t info;
            int count = mp3dec_decode_frame(&_decoder, _input + _at, _have - _at, out, &info);
            _at += info.frame_bytes;
            if (!info.frame_bytes) { _at = _have; continue; }
            if (!count) continue;
            _rate = info.hz;
            if (info.channels == 1) for (int i = count - 1; i >= 0; i--) out[i * 2] = out[i * 2 + 1] = out[i];
            return count;
        }
        return 0;
    }

    void rewind() {
        mp3dec_init(&_decoder);
        _position = _have = _at = 0;
        refill();
        if (_have > 10 && !memcmp(_input, "ID3", 3)) { // Can contain pictures.
            size_t tag = 10 + ((_input[6] & 127) << 21 | (_input[7] & 127) << 14 | (_input[8] & 127) << 7 | (_input[9] & 127));
            _position = std::min(tag, _file.size());
            _have = _at = 0;
        }
        if (_from > 0) { // The files have the same bitrate all the way.
            refill();
            static constexpr int kilobits[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
            for (size_t i = _at; i + 3 < _have; i++) if (_input[i] == 0xFF && (_input[i + 1] & 0xFE) == 0xFA) {
                const size_t skip = size_t(_from * kilobits[_input[i + 2] >> 4] * 125);
                if (skip + CHUNK < _file.size()) { _position = skip + (_position - (_have - i)); _have = _at = 0; }
                break;
            }
        }
    }

    void begin() {
        for (ndspWaveBuf &wave : _waves) wave = {};
        rewind();
        _started = false; _count = _ends = 0;
    }

    // A single piece of the music, some milliseconds. With `late` only when there's less than a third of a second left.
    bool step(bool late) {
        if (_broken) return false;
        int done = 0;
        for (ndspWaveBuf &wave : _waves) done += wave.status == NDSP_WBUF_DONE || wave.status == NDSP_WBUF_FREE;
        if (!done || late && done < BUFFERS / 2) return false;
        if (_started && done == BUFFERS && _count == 0) stats.underruns++;
        ndspWaveBuf &wave = _waves[_next];
        if (wave.status != NDSP_WBUF_FREE && wave.status != NDSP_WBUF_DONE) return false;
        int16_t *out = _pcm + _next * BUFFER_SAMPLES * 2;
        const u64 start = svcGetSystemTick();
        const int got = frame(out + _count * 2);
        if (!got) { _ends++; rewind(); }
        _count += got;
        if (got) { const float share = float(svcGetSystemTick() - start) * _rate / (float(SYSCLOCK_ARM11) * got); stats.decodeShare = stats.decodeShare ? stats.decodeShare * 0.97f + share * 0.03f : share; }
        if (_count + 1152 <= BUFFER_SAMPLES && _ends < 2) return true;
        if (!_count) { _broken = true; return false; } // Not an MP3.
        DSP_FlushDataCache(out, _count * 4);
        if (!_started) {
            ndspChnSetFormat(MUSIC_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
            ndspChnSetRate(MUSIC_CHANNEL, _rate);
            _started = true;
        }
        wave = {};
        wave.data_pcm16 = out;
        wave.nsamples = _count;
        ndspChnWaveBufAdd(MUSIC_CHANNEL, &wave);
        _next = (_next + 1) % BUFFERS; _count = _ends = 0;
        return true;
    }

    void loop() {
        begin();
        while (!_stop) if (!step(false)) svcSleepThread(20000000);
        ndspChnWaveBufClear(MUSIC_CHANNEL);
    }

    bool isPlaying() const { return _thread || _shared; }

    static bool decodeSome(bool late) {
        LightLock_Lock(&musicLock);
        const bool did = decoding && decoding->step(late);
        LightLock_Unlock(&musicLock);
        return did;
    }

    ndspWaveBuf _waves[BUFFERS] = {};
    bool _started = false, _broken = false, _shared = false;
    int _count = 0, _ends = 0; // Of the buffer that is being filled.
    Blob _file;
    mp3dec_t _decoder;
    uint8_t _input[CHUNK];
    size_t _position = 0, _have = 0, _at = 0;
    int16_t *_pcm = nullptr;
    int _rate = 44100, _next = 0;
    float _volume = 1;
    Thread _thread = nullptr;
    volatile bool _stop = false;
    bool _closed = false;
    float _from = 0;
};

CtrListener listenerProxy;
} // namespace

CtrListener *provider = &listenerProxy;

void CtrListener::SetListenerPosition(float x, float y, float z) {
    listener.x = x; listener.y = y; listener.z = z;
    if (ready) update(); // The last thing that `AudioPlayer` sets for a frame.
}

void CtrListener::SetOrientation(float yaw, float) { listener.yaw = yaw; }

void ctrAudioFrame() { unpackMore(); }

bool ctrAudioInit() {
    if (ready) return true;
    Result result = ndspInit();
    ready = R_SUCCEEDED(result);
    if (!ready) MM_WARNING("No sound: {:08x}. The DSP program might be missing, see dsp1 or Rosalina.", unsigned(result));
    return ready;
}

void ctrAudioExit() {
    if (!ready) return;
    for (CtrSample *sample : samples) sample->Stop();
    // Its thread runs on the other core. When it's still busy while the program ends, memory disappears under it, and the system reports an error.
    for (CtrTrack *track : tracks) track->Stop();
    ready = false;
    ndspExit();
}

CtrAudioStats ctrAudioStats() { return stats; }
PAudioDataSource CreateCtrSound(std::function<Blob(size_t *)> load) { return std::make_shared<CtrSound>(std::move(load)); }
PAudioSample CreateAudioSample() { return std::make_shared<CtrSample>(); }
/** The music is this much quieter until the next track, or until it's changed back. */
void ctrMusicShare(float share) { musicShare = share; for (CtrTrack *track : tracks) track->SetVolume(track->GetVolume()); }

PAudioTrack CreateAudioTrack(Blob mp3) { return std::make_shared<CtrTrack>(std::move(mp3)); }
