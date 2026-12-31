// Videos: Smacker & Bink decoded by FFmpeg, straight into a texture. Files are read piece by piece.
#include <3ds.h>
#include <algorithm>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/log.h>
}

#include "Application/GameConfig.h"
#include "Application/Game.h"
#include "CtrProfile.h"
#include "CtrRenderer.h"
#include "Utility/GameVariant.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Timer.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "Library/Logger/Logger.h"
#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

class FFmpegLogProxy {};
MPlayer *pMediaPlayer = nullptr;
PMovie pMovie_Track;

int ctrMovieFrames = 0; bool ctrMovieCheck = false;
static constexpr int VIDEO_CHANNELS[2] = {23, 22}; // See CHANNEL_COUNT in CtrAudio.cpp.

static CtrRenderer *renderer() { return dynamic_cast<CtrRenderer *>(render); }

class CtrMovie : public IMovie {
 public:
    explicit CtrMovie(Blob file) : _file(std::move(file)) {}
    virtual ~CtrMovie() override {
        if (CtrRenderer *r = renderer()) r->topArea = {};
        for (Sound &sound : _sound) if (sound.on) ndspChnReset(sound.channel);
        for (Sound &sound : _sound) for (auto &wave : sound.waves) linearFree(wave->data_pcm16);
        if (_inUse) gspWaitForVBlank(), gspWaitForVBlank(); // The GPU might still be reading the last picture.
        for (CtrTexture *picture : _pictures) CtrTexture::destroy(picture);
        avcodec_free_context(&_video);
        for (Sound &sound : _sound) avcodec_free_context(&sound.decoder);
        av_frame_free(&_frame);
        av_packet_free(&_packet);
        if (_format) avformat_close_input(&_format);
        if (_io) { av_freep(&_io->buffer); avio_context_free(&_io); }
    }

    bool open() {
        av_log_set_level(AV_LOG_QUIET);
        constexpr int BUFFER = 32 * 1024;
        _io = avio_alloc_context(static_cast<uint8_t *>(av_malloc(BUFFER)), BUFFER, 0, this, &read, nullptr, &seek);
        _format = avformat_alloc_context();
        _frame = av_frame_alloc();
        _packet = av_packet_alloc();
        if (!_io || !_format || !_frame || !_packet) return false;
        _format->pb = _io;
        if (avformat_open_input(&_format, "", nullptr, nullptr) < 0) return false; // Frees the context on error.
        for (unsigned i = 0; i < _format->nb_streams; i++) {
            AVStream *stream = _format->streams[i];
            const bool isSound = stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO; // Can be two of them: in the intro of MM6, the second one is the voice.
            AVCodecContext **context = stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO ? &_video : isSound ? &_sound[_sound[0].decoder ? 1 : 0].decoder : nullptr;
            const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
            if (!context || *context || !codec) continue;
            *context = avcodec_alloc_context3(codec);
            avcodec_parameters_to_context(*context, stream->codecpar);
            if (avcodec_open2(*context, codec, nullptr) < 0) { avcodec_free_context(context); continue; }
            (!isSound ? _videoStream : context == &_sound[0].decoder ? _sound[0].stream : _sound[1].stream) = i;
        }
        if (!_video) return false;
        _width = _video->width;
        _height = _video->height;
        AVStream *stream = _format->streams[_videoStream];
        _frameMs = stream->time_base.num * 1000.0 / stream->time_base.den;
        for (CtrTexture *&picture : _pictures) if (!(picture = CtrTexture::createEmpty(_width, _height))) return false;
        for (int i = 0; i < 2; i++) if (AVCodecContext *decoder = _sound[i].decoder; decoder && decoder->ch_layout.nb_channels >= 1 && decoder->ch_layout.nb_channels <= 2) {
            float mix[12] = {0.8f, 0.8f};
            if (_sound[1].decoder) mix[0] = mix[1] = i ? 0.8f : 0.6f; // The voice has to be heard over the music.
            const int channel = _sound[i].channel = VIDEO_CHANNELS[i];
            ndspChnReset(channel);
            ndspChnSetInterp(channel, NDSP_INTERP_LINEAR);
            ndspChnSetRate(channel, decoder->sample_rate);
            ndspChnSetFormat(channel, decoder->ch_layout.nb_channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
            ndspChnSetMix(channel, mix);
            _sound[i].on = true;
        }
        return true;
    }

    virtual unsigned int GetWidth() const override { return _width; }
    virtual unsigned int GetHeight() const override { return _height; }
    virtual bool Play(bool) override { if (!_playing) { _playing = true; _start = svcGetSystemTick(); } return true; }
    virtual bool Stop() override { _playing = false; return false; }
    virtual bool IsPlaying() const override { return _playing; }
    virtual Blob GetFrame() override { return {}; }
    virtual std::string GetFormat() override { return _format->iformat->name; }
    virtual void PlayBink() override {}
    virtual bool prepare() override { return true; }

    /** Decodes everything up to the current time. Late frames aren't shown, but every frame is based on the previous one. */
    void advance() {
        CTR_PROFILE("Video");
        if (CtrWorld::draft) return;
        for (Sound &sound : _sound) while (!sound.waves.empty() && sound.waves.front()->status == NDSP_WBUF_DONE) { linearFree(sound.waves.front()->data_pcm16); sound.waves.pop_front(); }
        u64 begin = svcGetSystemTick();
        bool fresh = false;
        while (_playing && now() >= _shown * _frameMs) {
            if (!decodeOne()) { _playing = false; break; }
            _shown++; ctrMovieFrames++;
            if (ctrMovieCheck) { // For tests of the decoder.
                static u32 sum = 0; for (int p = 0; p < 3 && _frame->data[p] && _frame->format != AV_PIX_FMT_PAL8; p++) for (int y = 0; y < (p ? _height / 2 : _height); y++) for (int x = 0; x < (p ? _width / 2 : _width); x++) sum = sum * 31 + _frame->data[p][y * _frame->linesize[p] + x];
                if (_shown % 30 == 0) printf("PRUEF %dx%d %d %08lx\n", _width, _height, _shown, sum);
            }
            fresh = true;
            if (svcGetSystemTick() - begin > 200 * CPU_TICKS_PER_MSEC) break; // Way too slow, show something at least.
        }
        if (fresh && _frame->data[0]) { _current ^= 1; convert(_pictures[_current]); _inUse = true; }
    }

    void draw(const Recti &rect) {
        CtrRenderer *r = renderer();
        if (r && _inUse) r->drawTexture(_pictures[_current], rect);
    }

    /** @return Whether the movie is over. */
    virtual bool renderFrame() override {
        if (hidKeysDown() & ~(KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT)) return true;
        advance();
        if (!_playing) return true;
        Sizei screen = render->GetRenderDimensions();
        float scale = std::min(float(screen.w) / _width, float(screen.h) / _height);
        int w = _width * scale, h = _height * scale;
        CtrRenderer *r = renderer();
        if (r) r->topArea = Recti((screen.w - w) / 2, (screen.h - h) / 2, w, h);
        draw(Recti((screen.w - w) / 2, (screen.h - h) / 2, w, h));
        return false;
    }

 private:
    double now() const { return (svcGetSystemTick() - _start) / CPU_TICKS_PER_MSEC; }

    static int read(void *self, uint8_t *to, int size) {
        CTR_PROFILE("V-Lesen");
        CtrMovie *movie = static_cast<CtrMovie *>(self);
        Blob part = movie->_file.subBlob(movie->_position, size);
        if (!part.size()) return AVERROR_EOF;
        memcpy(to, part.data(), part.size());
        movie->_position += part.size();
        return part.size();
    }
    static int64_t seek(void *self, int64_t offset, int whence) {
        CtrMovie *movie = static_cast<CtrMovie *>(self);
        int64_t size = movie->_file.size();
        whence &= ~AVSEEK_FORCE;
        if (whence == AVSEEK_SIZE) return size;
        int64_t target = whence == SEEK_SET ? offset : whence == SEEK_CUR ? movie->_position + offset : size + offset;
        if (target < 0 || target > size) return AVERROR(EINVAL);
        return movie->_position = target;
    }

    bool decodeOne() {
        while (av_read_frame(_format, _packet) >= 0) {
            bool isVideo = _packet->stream_index == _videoStream;
            if (isVideo) {
                CTR_PROFILE("V-Bild");
                if (avcodec_send_packet(_video, _packet) >= 0) avcodec_receive_frame(_video, _frame);
            } else for (Sound &track : _sound) if (_packet->stream_index == track.stream && track.on) {
                CTR_PROFILE("V-Ton");
                AVFrame *sound = av_frame_alloc();
                if (avcodec_send_packet(track.decoder, _packet) >= 0) while (sound && avcodec_receive_frame(track.decoder, sound) >= 0) play(track, sound);
                av_frame_free(&sound);
            }
            av_packet_unref(_packet);
            if (isVideo) return true;
        }
        return false;
    }

    struct Sound {
        AVCodecContext *decoder = nullptr;
        int stream = -1, channel = 0;
        bool on = false;
        std::deque<std::unique_ptr<ndspWaveBuf>> waves;
    };

    void play(Sound &track, const AVFrame *sound) {
        int channels = sound->ch_layout.nb_channels, count = sound->nb_samples * channels;
        if (count <= 0) return;
        int16_t *data = static_cast<int16_t *>(linearAlloc(count * 2));
        if (!data) return;
        const uint8_t *in = sound->data[0];
        for (int i = 0; i < count; i++) {
            float value = 0;
            switch (sound->format) {
            case AV_SAMPLE_FMT_U8: data[i] = (in[i] - 128) * 256; continue;
            case AV_SAMPLE_FMT_S16: data[i] = reinterpret_cast<const int16_t *>(in)[i]; continue;
            case AV_SAMPLE_FMT_FLT: value = reinterpret_cast<const float *>(in)[i]; break;
            case AV_SAMPLE_FMT_FLTP: value = reinterpret_cast<const float *>(sound->data[i % channels])[i / channels]; break;
            default: break;
            }
            data[i] = std::clamp(value * 32767.0f, -32768.0f, 32767.0f);
        }
        DSP_FlushDataCache(data, count * 2);
        ndspWaveBuf *wave = track.waves.emplace_back(std::make_unique<ndspWaveBuf>()).get();
        *wave = {};
        wave->data_pcm16 = data;
        wave->nsamples = sound->nb_samples;
        ndspChnWaveBufAdd(track.channel, wave);
    }

    void convert(CtrTexture *picture) {
        CTR_PROFILE("V-Farben");
        static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
        uint16_t *dst = static_cast<uint16_t *>(picture->tex.data);
        int tw = picture->tex.width;
        if (_frame->format == AV_PIX_FMT_PAL8) {
            uint16_t colors[256];
            const uint32_t *palette = reinterpret_cast<const uint32_t *>(_frame->data[1]);
            for (int i = 0; i < 256; i++) { uint32_t c = palette[i]; colors[i] = (c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F); }
            for (int y = 0; y < _height; y++) {
                const uint8_t *in = _frame->data[0] + y * _frame->linesize[0];
                uint16_t *out = dst + (y & ~7) * tw + order[y & 7] * 2;
                int x = 0;
                for (; x + 8 <= _width; x += 8, in += 8, out += 64) {
                    out[0] = colors[in[0]]; out[1] = colors[in[1]]; out[4] = colors[in[2]]; out[5] = colors[in[3]];
                    out[16] = colors[in[4]]; out[17] = colors[in[5]]; out[20] = colors[in[6]]; out[21] = colors[in[7]];
                }
                for (; x < _width; x++) out[order[x & 7]] = colors[*in++];
            }
        } else if (_frame->format == AV_PIX_FMT_YUV420P || _frame->format == AV_PIX_FMT_YUVA420P) {
            // One table per channel, with room for values that have to be clamped.
            static uint16_t red[1024], green[1024], blue[1024];
            static int16_t luma[256], rv[256], gu[256], gv[256], bu[256];
            if (!red[1023]) {
                for (int i = 0; i < 1024; i++) { int v = std::clamp(i - 384, 0, 255); red[i] = (v >> 3) << 11; green[i] = (v >> 2) << 5; blue[i] = v >> 3; }
                for (int i = 0; i < 256; i++) {
                    luma[i] = 384 + (i - 16) * 298 / 256; rv[i] = (i - 128) * 409 / 256; gu[i] = -(i - 128) * 100 / 256; gv[i] = -(i - 128) * 208 / 256; bu[i] = (i - 128) * 516 / 256;
                }
            }
            // In the order in which the texture is stored: four pixels at once, which share one color, and never back.
            static constexpr uint8_t quads[16][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {2, 0}, {3, 0}, {2, 1}, {3, 1}, {0, 2}, {1, 2}, {0, 3}, {1, 3}, {2, 2}, {3, 2}, {2, 3}, {3, 3}};
            const int ls = _frame->linesize[0], lu = _frame->linesize[1], lv = _frame->linesize[2];
            for (int ty = 0; ty < _height; ty += 8) {
                uint32_t *out = reinterpret_cast<uint32_t *>(dst + ty * tw);
                for (int tx = 0; tx < _width; tx += 8) {
                    const uint8_t *luminance = _frame->data[0] + ty * ls + tx, *us = _frame->data[1] + ty / 2 * lu + tx / 2, *vs = _frame->data[2] + ty / 2 * lv + tx / 2;
                    for (auto [qx, qy] : quads) {
                        const int u = us[qy * lu + qx], v = vs[qy * lv + qx];
                        const uint16_t *r = red + rv[v], *g = green + gu[u] + gv[v], *b = blue + bu[u];
                        const uint8_t *in = luminance + qy * 2 * ls + qx * 2;
                        int a = luma[in[0]], c = luma[in[1]];
                        *out++ = (r[a] | g[a] | b[a]) | (r[c] | g[c] | b[c]) << 16;
                        a = luma[in[ls]]; c = luma[in[ls + 1]];
                        *out++ = (r[a] | g[a] | b[a]) | (r[c] | g[c] | b[c]) << 16;
                    }
                }
            }
        }
        C3D_TexFlush(&picture->tex);
    }

    Blob _file;
    int64_t _position = 0;
    AVIOContext *_io = nullptr;
    AVFormatContext *_format = nullptr;
    AVCodecContext *_video = nullptr;
    Sound _sound[2];
    int _videoStream = -1;
    AVFrame *_frame = nullptr;
    AVPacket *_packet = nullptr;
    CtrTexture *_pictures[2] = {};
    int _current = 0, _width = 0, _height = 0, _shown = 0;
    double _frameMs = 100;
    bool _playing = false, _inUse = false;
    u64 _start = 0;
};

MPlayer::MPlayer() = default;
MPlayer::~MPlayer() { pMovie_Track.reset(); }

void MPlayer::Initialize() {
    const std::string first = isMm6() ? "anims/anims1.vid" : isMm8() ? "anims/mightdod.vid" : "anims/might7.vid";
    const std::string second = isMm6() ? "anims/anims2.vid" : isMm8() ? "anims/magicdod.vid" : "anims/magic7.vid";
    if (dfs->exists(first)) might_list.open(dfs->read(first));
    if (dfs->exists(second)) magic_list.open(dfs->read(second));
}

Blob MPlayer::LoadMovie(std::string_view name) {
    for (const VidReader *list : {&might_list, &magic_list}) for (const char *extension : {"", ".bik", ".smk"}) // Those of MM6 have no extension.
        if (std::string file = std::string(name) + extension; list->isOpen() && list->exists(file)) return list->read(file);
    return {};
}

static std::unique_ptr<CtrMovie> openMovie(Blob file) {
    if (!file.size()) return nullptr;
    auto movie = std::make_unique<CtrMovie>(std::move(file));
    if (movie->open()) return movie;
    MM_ERROR("Can't play video.");
    return nullptr;
}

std::unique_ptr<IMovie> MPlayer::loadFullScreenMovie(std::string_view name) { return openMovie(LoadMovie(name)); }

void MPlayer::PlayFullscreenMovie(std::string_view name) {
    if (engine->config->debug.NoVideo.value()) return;
    std::shared_ptr<CtrMovie> movie = openMovie(LoadMovie(name));
    if (!movie) return;
    pMovie_Track = movie;
    gameTimer->setPaused(true);
    pAudioPlayer->pauseLooping();
    pAudioPlayer->MusicPause();
    current_screen_type = SCREEN_VIDEO;
    movie->Play(false);
    while (true) {
        MessageLoopWithWait();
        render->ClearTarget(Color());
        render->BeginScene2D();
        if (!movie->IsPlaying() || movie->renderFrame()) break;
        render->Present();
    }
    render->Present();
    if (CtrRenderer *r = renderer()) r->topArea = {};
    current_screen_type = SCREEN_GAME;
    pMovie_Track = nullptr;
    engine->_messageQueue->clear();
}

void MPlayer::OpenHouseMovie(std::string_view name, bool) {
    if (IsMoviePlaying()) return;
    gameTimer->setPaused(true);
    pAudioPlayer->pauseLooping();
    pAudioPlayer->MusicPause();
    if (engine->config->debug.NoVideo.value()) return;
    pMovie_Track = nullptr;
    pMovie_Track = openMovie(LoadMovie(name));
    sInHouseMovie = name;
}

void MPlayer::HouseMovieLoop() {
    if (!pMovie_Track || engine->config->debug.NoVideo.value()) return;
    pMovie_Track->Play(false);
    render->BeginScene2D();
    CtrMovie *movie = static_cast<CtrMovie *>(pMovie_Track.get());
    movie->advance();
    if (!movie->IsPlaying()) { // Starts over.
        pMovie_Track = nullptr;
        pMovie_Track = openMovie(LoadMovie(sInHouseMovie));
        if (!pMovie_Track) return;
        movie = static_cast<CtrMovie *>(pMovie_Track.get());
        movie->Play(false);
        movie->advance();
    }
    const auto &config = render->config->graphics;
    Sizei screen = render->GetRenderDimensions();
    if (isMm8()) movie->draw(Recti(8, 23, 460, 344)); // Below the upper edge of the frame.
    else movie->draw(Recti(config.HouseMovieX1.value(), config.HouseMovieY1.value(), screen.w - config.HouseMovieX2.value(), screen.h - config.HouseMovieY2.value()));
}

bool MPlayer::IsMoviePlaying() const { return pMovie_Track && pMovie_Track->IsPlaying(); }
bool MPlayer::StopMovie() { return pMovie_Track ? pMovie_Track->Stop() : false; }

void MPlayer::Unload() {
    if (pMovie_Track) pMovie_Track->Stop();
    pMovie_Track = nullptr;
    if (!GameOverNoSound) {
        pAudioPlayer->MusicResume();
        pAudioPlayer->resumeSounds();
    }
    gameTimer->setPaused(false);
}
