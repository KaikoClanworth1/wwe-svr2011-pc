// Part of src/hd_movies.cpp on Switch (inside its anonymous namespace): an .mp4's pictures from FFmpeg's H.264
// decoder (nx_media.h), on a thread behind the game's.
bool Probe(const fs::path& mp4, double* seconds, uint32_t* sw, uint32_t* sh) {
  std::string error;
  if (svr2011::nx::ProbeVideo(mp4, seconds, sw, sh, &error)) return true;
  REXLOG_WARN("[svr2011] hd movies: {}: {}", mp4.filename().string(), error);
  return false;
}

class Decoder : public DecoderBase {
 public:
  explicit Decoder(HdMovie movie) : DecoderBase(std::move(movie)) { Start(); }
  ~Decoder() override { Stop(); }

 private:
  void Run() override {
    svr2011::nx::MediaThreadStart();
    const double from = svr2011::nx::MediaThreadSeconds();
    svr2011::nx::VideoReader reader;
    std::string error;
    const std::string name = movie_.mp4.filename().string();
    if (!reader.Open(movie_.mp4, &error)) {
      REXLOG_WARN("[svr2011] hd movies: can't decode {}: {}", name, error);
      return;
    }
    double last = -1;
    bool ended = false;
    int frames = 0, late_frames = 0;
    while (!stop_) {
      if (Looped(last)) {
        Clear();
        last = -1;
        ended = !reader.Restart();
      }
      if (ended || Ahead(last)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        continue;
      }
      Frame f;
      f.nv12.resize(size_t(w_) * h_ * 3 / 2);
      const bool late = Late(last);
      if (!reader.Read(w_, h_, late, f.nv12.data(), &f.time)) {
        ended = true;  // (the last frame stays until the game loops or closes)
        continue;
      }
      ++frames, late_frames += late;
      f.ready = true;
      last = f.time;
      Push(std::move(f));
    }
    if (frames)
      REXLOG_INFO("[svr2011] hd movies: {} ({}x{} at {}x{}): {} frames, {:.2f} ms of processor time each, {} while late", name,
                  reader.width(), reader.height(), w_, h_, frames,
                  (svr2011::nx::MediaThreadSeconds() - from) * 1000.0 / frames, late_frames);
  }
};
