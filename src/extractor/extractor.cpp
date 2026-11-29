// The list of extraction tasks, run one file at a time.

#include "extractor/extractor.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace piu::extract {
namespace {

constexpr double kAudioWeightPerFrame = 1.0 / 150.0;
constexpr double kIntroWeight = 30.0;

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

std::string stem_of(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  return lower(dot == std::string::npos ? name : name.substr(0, dot));
}

bool has_suffix(const std::string& name, const char* suffix) {
  const std::string lowered = lower(name);
  const std::string wanted = suffix;
  return lowered.size() >= wanted.size() && lowered.compare(lowered.size() - wanted.size(), wanted.size(), wanted) == 0;
}

bool is_ptx(const std::uint8_t* data, std::size_t size) { return size >= 16 && std::memcmp(data, "PTX\0", 4) == 0; }

Bytes to_bytes(const std::string& text) { return Bytes(text.begin(), text.end()); }

}  // namespace

bool Extractor::fail(const std::string& message) {
  error_ = message;
  return false;
}

void Extractor::add_task(double weight, std::function<bool(OutputFile&)> run) {
  total_weight_ += weight;
  tasks_.push_back({weight, std::move(run)});
}

bool Extractor::open(std::unique_ptr<ByteSource> source) {
  if (!cd_.open(std::move(source), error_)) return false;
  return prepare();
}

// Library layout (3rd):
//   stage.cfg, piu.bin
//   png/<res>/<stem>.png      textures inside BGA/<res>.DAT (RES v2)
//   png/title/<stem>.png      TITLE/Tnnk.PTX
//   png/intro.png             BGA/INTRO.DAT as one sheet
//   spr/<res>/<name>          .SPR and .SP2 inside each .DAT, as they are
//   bga/<res>.json            the BGA inside each .DAT
//   charts/<stem>.json        STEP/*.NOT
//   wav/trackNN.wav           every audio track, numbered as on the disc (1-64)
bool Extractor::prepare() {
  const auto copy_file = [this](const std::string& path, const std::string& name, double weight) {
    add_task(weight, [this, path, name](OutputFile& out) {
      auto file = cd_.read_file(path);
      if (!file) return fail("wrong-disc");
      out = {name, std::move(*file)};
      return true;
    });
  };
  copy_file("Piu/STAGE.CFG", "stage.cfg", 1.0);
  copy_file("Piu/PIU.BIN", "piu.bin", 1.0);

  const std::vector<IsoEntry> containers = cd_.list("Piu/BGA");
  if (containers.empty()) return fail("wrong-disc");
  bool any_res = false;
  for (const IsoEntry& container : containers) {
    if (!has_suffix(container.name, ".dat") || lower(container.name) == "intro.dat") continue;
    auto data = cd_.read_file("Piu/BGA/" + container.name);
    if (!data) return fail("read-failed");
    auto shared = std::make_shared<Bytes>(std::move(*data));
    const auto entries = parse_res(*shared);
    if (!entries) return fail("damaged");
    any_res = true;
    containers_.push_back(shared);
    const std::string res = stem_of(container.name);
    for (const ResEntry& entry : *entries) {
      const std::uint8_t* bytes = shared->data() + entry.offset;
      if (has_suffix(entry.name, ".bga")) {
        add_task(0.3, [this, shared, entry, res](OutputFile& out) {
          const Bytes file(shared->begin() + static_cast<std::ptrdiff_t>(entry.offset),
                           shared->begin() + static_cast<std::ptrdiff_t>(entry.offset + entry.size));
          const std::string json = bga_to_json(file, entry.name);
          if (json.empty()) return fail("damaged");
          out = {"bga/" + res + ".json", to_bytes(json)};
          return true;
        });
      } else if (has_suffix(entry.name, ".spr") || has_suffix(entry.name, ".sp2")) {
        add_task(0.1, [shared, entry, res](OutputFile& out) {
          const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
          out = {"spr/" + res + "/" + lower(entry.name), Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
          return true;
        });
      } else if (has_suffix(entry.name, ".ptx")) {
        if (!is_ptx(bytes, entry.size)) return fail("damaged");
        add_task(1.0, [this, shared, entry, res](OutputFile& out) {
          const auto image = decode_ptx(shared->data() + entry.offset, entry.size);
          if (!image) return fail("damaged");
          out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
          return true;
        });
      }
    }
  }
  if (!any_res) return fail("wrong-disc");

  for (const IsoEntry& entry : cd_.list("Piu/TITLE")) {
    if (!has_suffix(entry.name, ".ptx")) continue;
    add_task(1.0, [this, entry](OutputFile& out) {
      auto file = cd_.read_file("Piu/TITLE/" + entry.name);
      if (!file) return fail("read-failed");
      const auto image = decode_ptx(file->data(), file->size());
      if (!image) return fail("damaged");
      out = {"png/title/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
      return true;
    });
  }

  add_task(kIntroWeight, [this](OutputFile& out) {
    auto file = cd_.read_file("Piu/BGA/INTRO.DAT");
    if (!file) return fail("wrong-disc");
    const auto sheet = intro_sheet(*file);
    if (!sheet) return fail("damaged");
    out = {"png/intro.png", encode_png(sheet->width, sheet->height, sheet->channels, sheet->pixels)};
    return true;
  });

  bool any_chart = false;
  for (const IsoEntry& entry : cd_.list("Piu/STEP")) {
    if (!has_suffix(entry.name, ".not")) continue;
    any_chart = true;
    add_task(0.3, [this, entry](OutputFile& out) {
      auto file = cd_.read_file("Piu/STEP/" + entry.name);
      if (!file) return fail("read-failed");
      const std::string json = not_to_json(*file, entry.name);
      if (json.empty()) return fail("damaged");
      out = {"charts/" + stem_of(entry.name) + ".json", to_bytes(json)};
      return true;
    });
  }
  if (!any_chart) return fail("wrong-disc");

  for (const CdTrack& track : cd_.tracks()) {
    if (!track.audio) continue;
    add_task(track.frames * kAudioWeightPerFrame, [this, track](OutputFile& out) {
      auto wav = cd_.read_audio_wav(track);
      if (!wav) return fail("read-failed");
      char name[32];
      std::snprintf(name, sizeof(name), "wav/track%02d.wav", track.number);
      out = {name, std::move(*wav)};
      return true;
    });
  }
  return true;
}

bool Extractor::next(OutputFile& out) {
  if (!error_.empty() || index_ >= tasks_.size()) return false;
  Task& task = tasks_[index_];
  if (!task.run(out)) return false;
  done_weight_ += task.weight;
  ++index_;
  return true;
}

}  // namespace piu::extract
