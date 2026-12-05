// The 3rd's selection (state 0xb): the mode, then the four songs of the stage.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

constexpr int kStateChoice = 0;
constexpr int kStateSongLoad = 1;

constexpr int kSelectTrack = 2;  // The selection's music.

// Sound calls of the selection: effect 4 on channel 3.
constexpr int kSoundConfirm = 4, kChannelConfirm = 3;
constexpr int kSoundStart = 3, kChannelStart = 2;

// BGA frames of 99.dat (98.dat in CHINESE).
constexpr int kModeText[6] = {360, 367, 375, 382, 390, 397};
constexpr int kModeButton = 480, kModeButtonUpRight = 600;
constexpr int kModeButtonDownRight = 720;
constexpr int kModeButtonDownLeft1 = 840, kModeButtonDownLeft2 = 960;
constexpr int kModeChosen[6] = {0, 300, 600, 0, 450, 150};              // Of 91.dat
// The players' state, 30 frames each.
constexpr int kP1In = 1260, kP1InChosen = 1320, kP1Credit = 1380, kP1Insert = 1440;
constexpr int kP2In = 1620, kP2InChosen = 1680, kP2Credit = 1740, kP2Insert = 1800;
constexpr int kStageSplash[4] = {2520, 2520, 2640, 2760};               // Of 83.dat
// Port: what the loading of phase 4 lasted on a cabinet, by the author's measure: TRY NEXT
// STAGE about 3 s; the mode's logo about 2 s in all, 0.5 s of it phase 3's animation.
constexpr int kHoldNextStage = 180;
constexpr int kHoldModeLogo = 90;
// The third couple stage and on: four rows of entries + 43.
constexpr int kCoupleRows[4][4] = {{1, 2, 4, 6}, {2, 3, 6, 7}, {1, 3, 4, 6}, {2, 4, 6, 8}};

// Positions of the four cards (OpenGL's y up) and the centers of their stars.
constexpr int kCardX[4] = {0xa1, 0x1e0, 0xa1, 0x1e0};
constexpr int kCardY[4] = {-0x8b, -0x8b, -0x16d, -0x16d};
constexpr int kStarX[4] = {191, 450, 191, 450};
constexpr int kStarY[4] = {340, 340, 115, 115};
constexpr int kPieceStar = 0x31;

// Pieces of arrow541.sp2.
constexpr int kPieceAnother = 0x22, kPieceMirror = 0x18, kPieceRandom = 0x1e;

// The panels of the selection, in order: up-left, up-right, down-left,
// down-right.
constexpr std::uint32_t kChoicePanels[4] = {input::kUpLeft, input::kUpRight, input::kDownLeft, input::kDownRight};

// The flags of each mode.
constexpr std::uint32_t kModeBits[6] = {0, 0x110, 0x210, 0x410, 0x20, 0x40};

}  // namespace

StageCfg parse_stage_cfg(const std::string& text) {
  StageCfg cfg;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    // strtok with " \n\r\t".
    std::vector<std::string> tokens;
    std::size_t i = 0;
    while (i < line.size()) {
      while (i < line.size() && std::strchr(" \n\r\t", line[i]) != nullptr) ++i;
      std::size_t j = i;
      while (j < line.size() && std::strchr(" \n\r\t", line[j]) == nullptr) ++j;
      if (j > i) tokens.push_back(line.substr(i, j - i));
      i = j;
    }
    if (tokens.empty()) continue;
    const auto number = [&](std::size_t k) { return k < tokens.size() ? std::atoi(tokens[k].c_str()) : 0; };
    const auto word = [&](std::size_t k) { return k < tokens.size() ? tokens[k] : std::string(); };
    if (tokens[0] == "SONG") {
      StageSong song;
      song.level = number(1) & 0xff;
      if (song.level != 0) {
        if (song.level >= 11) {
          song.flag = 1;
          song.level -= 10;
        }
        song.cd_id = number(2);
        song.name = word(3);
      }
      cfg.songs.push_back(song);
    } else if (tokens[0] == "TRACK") {
      cfg.tracks.push_back({number(1), word(2), word(3)});
    } else if (tokens[0] == "OFFSET") {
      for (int k = 0; k < 4; ++k) cfg.offset[k] = number(static_cast<std::size_t>(k + 1));
    }
  }
  return cfg;
}

const StageTrack* Machine::track(int cd_id) const {
  // + CD_ID * 0x22: the lines of TRACK in their order.
  if (cd_id < 0 || cd_id >= static_cast<int>(stage_cfg_.tracks.size())) return nullptr;
  return &stage_cfg_.tracks[static_cast<std::size_t>(cd_id)];
}

int Machine::countdown() const { return 0x1e - static_cast<int>(since_reset_ / 0xf0); }

void Machine::select_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    state_ = 0x1c;
    return;
  }
  switch (select_phase_) {
    case 0: select_load(); break;
    case 1: select_mode_in(gl); break;
    case 2: select_mode(gl); break;
    case 3: select_mode_out(gl); break;
    case 4: select_songs_load(gl); break;
    case 5: select_songs_in(gl); break;
    case 6: select_songs(gl); break;
    case 7: select_start(); break;
    case 8: select_event_load(gl); break;
    case 9:
      select_frame_ = 0;
      since_reset_ = 0;
      select_phase_ = 10;
      break;
    case 10: select_event(gl); break;
    case 11: select_event_start(); break;
    default: break;
  }
  // In the phases 2, 6 and 10 a player can still join, and the pads type codes.
  if (select_phase_ == 2 || select_phase_ == 6 || select_phase_ == 10) {
    select_join();
    select_codes();
  }
  ++select_frame_;
}

void Machine::select_load() {
  host_.stop_track();
  load_bga(screen_, config_.language == 2 ? "98" : "99");
  load_bga(cards_, "91");
  bga_color(1, 1);
  select_frame_ = 0;
  select_mode_ = 0;
  select_phase_ = 1;
  select_choice_ = -1;
  select_last_ = -1;
  host_.play_track(kSelectTrack);
}

void Machine::draw_mode_buttons(Gl2D& gl, bool animate) {
  for (int i = 0; i < 4; ++i) {
    int base = kModeButton;
    if (i == 1) base = kModeButtonUpRight;
    if (i == 2) base = (players_ & 3) == 3 ? kModeButtonDownLeft2 : kModeButtonDownLeft1;
    if (i == 3) base = kModeButtonDownRight;
    const int t = animate && i == select_choice_ ? select_frame_ % 0x4b : 0;
    draw_bga(gl, screen_, base + t);
  }
}

void Machine::draw_players(Gl2D& gl) {
  const int k = select_frame_ % 0x1e;
  const bool chosen = select_choice_ != -1;
  if ((players_ & 1) != 0) {
    draw_bga(gl, screen_, k + (chosen ? kP1InChosen : kP1In));
  } else if ((players_ & 0x20) == 0) {
    draw_bga(gl, screen_, k + (credits() != 0 ? kP1Credit : kP1Insert));
  }
  if ((players_ & 2) != 0) {
    draw_bga(gl, screen_, k + (chosen ? kP2InChosen : kP2In));
    return;
  }
  if ((players_ & 0x20) != 0) return;
  draw_bga(gl, screen_, k + (credits() != 0 ? kP2Credit : kP2Insert));
}

void Machine::draw_modifiers(Gl2D& gl) {
  // The icons of the codes, the stage and the DEMO mark.
  gl.color(1, 1, 1, 1);
  if ((players_ & 0x10000) != 0) ui_.piece(gl, 4, 0x140, kPieceAnother);
  if ((players_ & 0x40) == 0) {
    if ((players_ & 0x1000) != 0) ui_.piece(gl, 4, 0x118, kPieceMirror);
    if ((players_ & 0x2000) != 0) ui_.piece(gl, 4, 0x118, kPieceRandom);
  }
  // Each player's modifiers down his side (P1 x 4, P2 x 600); DOUBLE shows them once.
  for (int k = 0; k < 2; ++k) {
    if ((players_ & 0x20) != 0 && (players_ & (k == 0 ? 2u : 1u)) != 0) continue;
    const std::uint32_t m = mods_[k];
    const int x = k == 0 ? 4 : 600;
    if ((m & 0x0e) != 0) ui_.piece(gl, x, 0xf0, 0x1b);   // speed
    if ((m & 0x200) != 0) ui_.piece(gl, x, 0xf0, 0x32);  // random speed
    if ((m & 0x10) != 0) ui_.piece(gl, x, 200, 0x1a);    // VANISH
    if ((m & 0x100) != 0) ui_.piece(gl, x, 200, 0x23);   // APPEAR
    if ((m & 0x20) != 0) ui_.piece(gl, x, 0xa0, 0x19);   // MIRROR
    if ((m & 0x40) != 0) ui_.piece(gl, x, 0x78, 0x20);   // RANDOM
    if ((m & 0x80) != 0) ui_.piece(gl, x, 0x50, 0x1f);   // no arrows
  }
  if (state_ != 2 || game_phase_ != 0) return;
  // The stage, at (279, 440): 0x2c 1st, 0x2d 2nd, 0x2e the last (always in EVENT, and the
  // 2nd of REMIX), 0x2f the 4th.
  int piece = -1;
  switch (stage_) {
    case 0: piece = config_.game_mode == 1 ? 0x2e : 0x2c; break;
    case 1: piece = (players_ & 0xc00) != 0 ? 0x2e : 0x2d; break;
    case 2: piece = 0x2e; break;
    case 3: piece = 0x2f; break;
    default: break;
  }
  if (piece >= 0) ui_.piece(gl, 0x117, 0x1b8, piece);
  if ((players_ & 0x100000) != 0) {
    // DEMO, blinking, at (120, 20) and (520, 20): piece 38 of arrow542.
    if (steady_hud_) {
      // Anti screen burn: blends like the two frames together (0.5 * yellow + 0.5 * half black).
      gl.color(0.6667f, 0.6667f, 0.1333f, 0.75f);
    } else if (game_frame_ % 2 != 0) {
      gl.color(1, 1, 0.2f, 1);
    } else {
      gl.color(0, 0, 0, 0.5f);
    }
    gl.push();
    gl.translate(120, 20);
    if (38 < static_cast<int>(ui_.arrow542.pieces.size())) draw_piece(gl, ui_.arrow542.pieces[38]);
    gl.translate(400, 0);
    if (38 < static_cast<int>(ui_.arrow542.pieces.size())) draw_piece(gl, ui_.arrow542.pieces[38]);
    gl.pop();
  }
}

void Machine::draw_countdown(Gl2D& gl, int t, int seconds) {
  draw_bga(gl, screen_, t);
  // Cells of 32x40 in font.tga, 8 a row from v = 0.6875, digit d in cell d + 2.
  if (!ui_.font.valid()) return;
  int value = seconds;
  int x = 0x24e;
  for (int i = 0; i < 2; ++i) {
    const int cell = value % 10 + 2;
    const float u0 = static_cast<float>(cell % 8) * 0.125f;
    const float v0 = static_cast<float>(cell / 8) * 0.15625f + 0.6875f;
    const float u1 = u0 + 0.125f, v1 = v0 + 0.15625f;
    const auto fx = static_cast<float>(x);
    gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, 0x1ae + 40, u0, v0}, {fx, 0x1ae, u0, v1}, {fx + 32, 0x1ae, u1, v1},
            {fx + 32, 0x1ae + 40, u1, v0});
    value /= 10;
    x -= 0x1c;
  }
}

void Machine::select_mode_in(Gl2D& gl) {
  const int k = select_frame_ / 2;
  draw_bga(gl, screen_, 0x168);
  draw_wave(gl);
  bga_color(1, static_cast<float>(k - 0x16) * 0.04545454680919647f);
  draw_mode_buttons(gl, false);
  draw_players(gl);
  bga_color(1, 1);
  draw_bga(gl, screen_, k < 0x1f ? k : 0x1e);
  if (k > 0x2b) {
    select_frame_ = 0;
    since_reset_ = 0;
    select_phase_ = 2;
  }
}

void Machine::select_mode(Gl2D& gl) {
  const int seconds = countdown();
  draw_bga(gl, screen_, kModeText[select_mode_]);
  draw_wave(gl);
  draw_mode_buttons(gl, true);
  draw_countdown(gl, 0x1e, seconds);
  draw_players(gl);
  draw_modifiers(gl);
  draw_hud(gl);
  if (select_frame_ > 3) {
    for (int player = 0; player < 2; ++player) {
      if ((players_ & (1u << player)) == 0) continue;
      for (int i = 0; i < 4; ++i) {
        if ((pressed_ & kChoicePanels[i] << (player * input::kPlayer2Shift)) != 0) {
          select_last_ = select_choice_;
          select_choice_ = i;
        }
      }
    }
  }
  if (select_choice_ != -1) {
    switch (select_choice_) {
      case 0: select_mode_ = 1; break;
      case 1: select_mode_ = 2; break;
      case 2: select_mode_ = (players_ & 3) == 3 ? 5 : 4; break;
      case 3: select_mode_ = 3; break;
      default: select_mode_ = 0; break;
    }
  }
  if ((select_choice_ == select_last_ && select_last_ != -1) || seconds < 1) {
    if (select_choice_ == -1) select_mode_ = 1;
    players_ |= kModeBits[select_mode_];
    select_phase_ = 3;
    select_frame_ = 0;
    host_.play_sound(kSoundConfirm, kChannelConfirm, false);
  }
  if ((players_ & 0x8000) != 0) {
    select_phase_ = 3;
    select_frame_ = 0;
    host_.play_sound(kSoundConfirm, kChannelConfirm, false);
  }
}

void Machine::select_mode_out(Gl2D& gl) {
  bga_color(1, 1);
  draw_bga(gl, screen_, kModeText[select_mode_]);
  draw_wave(gl);
  bga_color(1, static_cast<float>(0x14 - select_frame_) * 0.05f);
  draw_mode_buttons(gl, false);
  bga_color(1, 1);
  draw_bga(gl, cards_, kModeChosen[select_mode_] + select_frame_ + 0x3c);
  if (select_frame_ < 0x1e) return;
  host_.stop_track();
  if ((players_ & 0x8000) != 0) {
    select_phase_ = 8;
    return;
  }
  if ((players_ & 0x40) != 0) players_ = (players_ & ~0x3000u) | 0x1000u;
  select_phase_ = 4;
}

void Machine::select_songs_load(Gl2D& gl) {
  // The original draws the stage's splash of 83.dat (TRY NEXT STAGE) and swaps, then
  // loads 99.dat and 90.dat from the CD: the screen keeps that picture, or the last one of
  // the mode's logo (phase 3), for as long as the loading takes. Here the loading takes
  // nothing, so the picture is held for the time measured on a cabinet (port values).
  if (load_hold_ < 0) {
    host_.stop_track();
    load_hold_ = stage_ != 0 ? kHoldNextStage : kHoldModeLogo;
  }
  if (load_hold_ > 0) {
    --load_hold_;
    bga_color(1, 1);
    if (stage_ != 0) {
      draw_bga(gl, bga83_, kStageSplash[stage_ & 3]);
    } else {
      // Phase 3's last frame (n = 30), still.
      draw_bga(gl, screen_, kModeText[select_mode_]);
      draw_wave(gl, false);
      draw_bga(gl, cards_, kModeChosen[select_mode_] + 0x1e + 0x3c);
    }
    return;
  }
  load_hold_ = -1;
  load_bga(screen_, config_.language == 2 ? "98" : "99");
  load_bga(cards_, "90");
  bga_color(1, 1);
  select_frame_ = 0;
  select_choice_ = -1;
  select_last_ = -1;
  select_phase_ = 5;

  const auto entry = [&](int index) {
    if (index >= 0 && index < static_cast<int>(stage_cfg_.songs.size())) {
      return stage_cfg_.songs[static_cast<std::size_t>(index)];
    }
    return StageSong{};
  };
  const auto take = [&](int first) {
    for (int i = 0; i < 4; ++i) offered_[i] = entry(first + i);
  };
  const int base = stage_ * 4;
  if ((players_ & 0x100) != 0) {
    take(base);
  } else if ((players_ & 0x200) != 0) {
    take(base + 12);
    // The third stage, after the second song, with 0.8 or more in it: the hidden one.
    if (stage_ == 2 && song_choice_ == 1 && stage_ratio_[1] >= 0.8f) offered_[3] = entry(60);
  } else if ((players_ & 0x20) != 0) {
    take(base + 0x1c);
    if (stage_ == 2 && song_choice_ <= 1 && stage_ratio_[1] >= 0.8f) offered_[2] = entry(61);
  } else if ((players_ & 0x40) != 0) {
    if (stage_ == 0 || stage_ == 1) {
      const int first = stage_ == 0 ? 12 : 20;
      for (int i = 0; i < 4; ++i) offered_[i] = entry(random_.next() % 2 + first + 2 * i);
    } else {
      const int row = random_.next() % 4;
      for (int i = 0; i < 4; ++i) offered_[i] = entry(kCoupleRows[row][i] + 0x2b);
    }
  } else if ((players_ & 0x400) != 0) {
    take(base + 0x2c);
    // The first stage below 0.9: one song earlier and without the last.
    if (stage_ == 1 && stage_ratio_[0] < 0.9f) {
      take(47);
      offered_[0] = entry(46);
    }
  } else if ((players_ & 0x800) != 0) {
    take(base + 0x34);
  }
}

void Machine::draw_card(Gl2D& gl, int x, int y, int id, int t) {
  // Layer `id` of 90.dat four times, 120 frames apart, moved by (x, y) of OpenGL.
  if (!cards_.player) return;
  const float dx = static_cast<float>(x), dy = static_cast<float>(-y);
  for (int k = 0; k < 4; ++k) {
    const int at = t + k * 0x78;
    cards_.player->draw_layer(gl.list(), id, static_cast<float>(at < 0 ? 0 : at), bga_brightness_, dx, dy,
                              bga_alpha_);
  }
}

void Machine::draw_cards(Gl2D& gl, bool animate) {
  for (int i = 0; i < 4; ++i) {
    const int t = animate && i == select_choice_ ? select_frame_ % 0x4b : 0;
    draw_card(gl, kCardX[i], kCardY[i], offered_[i].cd_id, t);
  }
}

void Machine::draw_stars(Gl2D& gl) {
  // A column of stars beside each card, bent along sin(a) * 240 with a in degrees.
  for (int s = 0; s < 4; ++s) {
    const int level = offered_[s].level;
    int angle = (level - 1) * -2;
    for (int i = 0; i < level; ++i) {
      const double lift = std::sin(static_cast<double>(angle) * 0.01745333333333334) * 240.0;
      const int y = kStarY[s] + static_cast<int>(lift);
      const int x = s % 2 == 0 ? kStarX[s] + 0x5a : kStarX[s] - 0x5a;
      ui_.piece(gl, x, y, kPieceStar);
      angle += 4;
    }
  }
}

void Machine::select_songs_in(Gl2D& gl) {
  const int k = select_frame_ / 2;
  draw_bga(gl, screen_, kModeText[select_mode_]);
  draw_wave(gl);
  draw_bga(gl, screen_, (k < 0x1f ? k : 0x1e) + 0x3c);
  bga_color(1, static_cast<float>(k - 0x16) * 0.04545454680919647f);
  draw_cards(gl, false);
  draw_players(gl);
  bga_color(1, 1);
  if (k > 0x2b) {
    select_frame_ = 0;
    since_reset_ = 0;
    select_phase_ = 6;
  }
}

void Machine::select_songs(Gl2D& gl) {
  const int seconds = countdown();
  draw_bga(gl, screen_, kModeText[select_mode_]);
  draw_wave(gl);
  draw_cards(gl, true);
  gl.color(1, 1, 1, 1);
  draw_stars(gl);
  draw_countdown(gl, 0x5a, seconds);
  draw_players(gl);
  draw_modifiers(gl);
  draw_hud(gl);
  if (select_frame_ > 3) {
    for (int player = 0; player < 2; ++player) {
      const std::uint32_t mask = player == 0 ? 0x821 : 0x822;
      if ((players_ & mask) == 0) continue;
      for (int i = 0; i < 4; ++i) {
        if ((pressed_ & kChoicePanels[i] << (player * input::kPlayer2Shift)) != 0) {
          select_frame_ = 0;
          select_last_ = select_choice_;
          select_choice_ = i;
        }
      }
    }
  }
  if (select_frame_ == 0) {
    host_.stop_track();
  } else if (select_choice_ != select_last_ && select_frame_ == 0x1e && select_choice_ >= 0) {
    // The preview: the song's CD_ID plus OFFSET's second number.
    host_.stop_track();
    host_.play_track(offered_[select_choice_].cd_id + stage_cfg_.offset[1]);
  }
  if ((select_last_ == select_choice_ && select_last_ != -1) || seconds < 1) {
    if (select_choice_ == -1) select_choice_ = 0;
    song_choice_ = select_choice_;
    since_reset_ = 0;
    select_phase_ = 7;
    select_frame_ = 0;
    host_.play_sound(kSoundConfirm, kChannelConfirm, false);
  }
}

void Machine::select_start() {
  host_.stop_track();
  const StageSong& song = offered_[song_choice_ & 3];
  std::string suffix;
  if ((players_ & 0x20) != 0) {
    if ((players_ & 3) == 3) players_ ^= 1;
    suffix = "_db";
    chart_flag_ = "-D";
  } else {
    const bool another = (players_ & 0x10000) != 0 && song.flag != 0;
    if ((players_ & 3) == 3) {
      if ((players_ & 0x3000) != 0) {
        suffix = another ? "3" : "1";
      } else {
        suffix = another ? "4" : "2";
      }
    } else {
      suffix = another ? "3" : "1";
    }
    chart_flag_ = "-S";
  }
  chart_ = song.name + suffix;
  const StageTrack* t = track(song.cd_id);
  song_bga_ = t != nullptr ? t->bga : std::string();
  show_title(t);
  // "run <chart>.stf <flag> <bga>" reaches the song start: state 1.
  state_ = kStateSongLoad;
}

void Machine::show_title(const StageTrack* t) {
  // The song's title, from TITLE/<title>1 to 5.PTX, straight to the screen.
  title_ready_ = false;
  if (t != nullptr) {
    Pixels screen{640, 480, 3, std::vector<std::uint8_t>(640 * 480 * 3, 0)};
    struct Piece {
      int file, x, y, w, h, from_x;
    };
    // The fifth file is 256 wide; its left half fills the top of the last column
    // and its right half the bottom.
    constexpr Piece kPieces[6] = {{1, 0, 0, 256, 256, 0},     {2, 256, 0, 256, 256, 0}, {3, 0, 256, 256, 224, 0},
                                  {4, 256, 256, 256, 224, 0}, {5, 512, 0, 128, 256, 0}, {5, 512, 256, 128, 224, 128}};
    bool any = false;
    for (const Piece& piece : kPieces) {
      const std::optional<Pixels> image = host_.pixels("png/title/" + t->title + std::to_string(piece.file));
      if (!image || image->channels < 3) continue;
      any = true;
      for (int y = 0; y < piece.h && y < image->height; ++y) {
        for (int x = 0; x < piece.w && piece.from_x + x < image->width; ++x) {
          const std::uint8_t* in = &image->data[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image->width) +
                                                 static_cast<std::size_t>(piece.from_x + x)) *
                                                static_cast<std::size_t>(image->channels)];
          std::uint8_t* out =
              &screen.data[(static_cast<std::size_t>(piece.y + y) * 640 + static_cast<std::size_t>(piece.x + x)) * 3];
          // The LFB holds RGB565: the low bits of each part are lost.
          out[0] = static_cast<std::uint8_t>(in[0] & 0xf8);
          out[1] = static_cast<std::uint8_t>(in[1] & 0xfc);
          out[2] = static_cast<std::uint8_t>(in[2] & 0xf8);
        }
      }
    }
    if (any) {
      title_texture_ = host_.upload(title_texture_.id, screen);
      title_ready_ = true;
    }
  }
}

void Machine::select_join() {
  // Start of a player who has not joined, while there are credits and the mode is
  // not DOUBLE for one.
  if (credits() == 0 || select_mode_ == 4) return;
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0 && (pressed_ & input::kCenter << (k * input::kPlayer2Shift)) != 0) {
      host_.play_sound(kSoundStart, kChannelStart, false);
      spend_credit();
      players_ |= 1u << k;
      if (config_.game_mode == 1) players_ |= 0x1000;
    }
  }
}

void Machine::select_codes() {
  // Every panel stepped goes into the buffer of both pads (P1 1 2 4 8 0x10, P2 0x11
  // 0x12 0x14 0x18 0x20) and into the player's own buffer (1 2 4 8 0x10) when he is in.
  constexpr std::uint8_t kPanels[5] = {1, 2, 4, 8, 0x10};
  constexpr std::uint8_t kBoth[2][5] = {{1, 2, 4, 8, 0x10}, {0x11, 0x12, 0x14, 0x18, 0x20}};
  const bool couple = (players_ & 0x40) != 0;
  for (int k = 0; k < 2; ++k) {
    for (int i = 0; i < 5; ++i) {
      if ((pressed_ & static_cast<std::uint32_t>(kPanels[i]) << (k * input::kPlayer2Shift)) == 0 || couple) continue;
      std::memmove(code_both_, code_both_ + 1, 9);
      code_both_[9] = kBoth[k][i];
    }
  }
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0 || couple) continue;
    for (int i = 0; i < 5; ++i) {
      if ((pressed_ & static_cast<std::uint32_t>(kPanels[i]) << (k * input::kPlayer2Shift)) == 0) continue;
      std::memmove(code_pad_[k], code_pad_[k] + 1, 7);
      code_pad_[k][7] = kPanels[i];
    }
  }
  for (int k = 0; k < 2; ++k) {
    if (((pressed_ >> (k * input::kPlayer2Shift)) & 0x1f) != 0) {
      check_codes(k);
      host_.play_sound(kSoundStart, kChannelStart, false);
    }
  }
}

void Machine::check_codes(int player) {
  // P1 and P2. The 13 codes of each pad, 1 DL, 2 DR, 4 C, 8 UL,
  // 0x10 UR.
  static constexpr std::uint8_t kPadCodes[13][8] = {
      {4, 4, 4, 4, 4, 4, 4, 4},      {4, 4, 16, 8, 4, 2, 1, 4},   {4, 4, 1, 4, 16, 2, 4, 8},
      {4, 4, 1, 4, 2, 4, 4, 4},      {4, 4, 2, 4, 4, 8, 4, 4},    {4, 4, 8, 4, 4, 4, 16, 4},
      {4, 1, 4, 2, 4, 16, 4, 8},     {8, 16, 4, 8, 16, 4, 8, 16}, {4, 4, 8, 16, 8, 16, 4, 4},
      {4, 4, 16, 8, 16, 8, 4, 4},    {1, 2, 4, 8, 2, 1, 4, 16},   {8, 16, 4, 1, 2, 4, 8, 16},
      {8, 16, 2, 4, 1, 4, 2, 1}};
  // The three codes of both pads.
  static constexpr std::uint8_t kBothCodes[3][10] = {{2, 1, 8, 16, 24, 32, 18, 17, 16, 24},
                                                     {18, 24, 16, 1, 8, 2, 17, 32, 17, 16},
                                                     {8, 2, 24, 18, 1, 16, 17, 32, 2, 24}};
  const std::uint32_t before_players = players_;
  std::uint32_t& mods = mods_[player];
  const std::uint32_t before_mods = mods;
  for (int code = 0; code < 13; ++code) {
    if (std::memcmp(code_pad_[player], kPadCodes[code], 8) != 0) continue;
    switch (code) {
      case 0: players_ &= 0xfff, mods = 0; break;                    // all off
      case 1: mods = (mods ^ 0x10) & ~0x100u; break;                // vanish
      case 2: mods ^= 0x20; break;                                  // mirror
      case 3: mods ^= 8; break;                                     // speed 8
      case 4: mods ^= 4; break;                                     // speed 4
      case 5: mods ^= 2; break;                                     // speed 2
      case 6: mods = (mods ^ 0x40) & ~0x100u; break;                // random
      case 7: mods ^= 0x80; break;                                  // no arrows
      case 8: players_ = (players_ & ~0x2000u) ^ 0x1000; break;     // P2 the same steps
      case 9: players_ = (players_ & ~0x1000u) ^ 0x2000; break;     // P2 the mirrored steps
      case 10: players_ ^= 0x4000; break;                           // DOUBLE: both halves
      case 11: mods = (mods & ~0x50u) ^ 0x100; break;               // appear
      case 12: mods = (mods & ~0x0eu) ^ 0x200; break;               // random speed
      default: break;
    }
    std::memset(code_pad_[player], 0, 8);
    break;
  }
  for (int code = 0; code < 3; ++code) {
    if (std::memcmp(code_both_, kBothCodes[code], 10) != 0) continue;
    if (code == 0) {
      // The list of every song, typed on the mode screen.
      if (select_phase_ == 2) players_ |= 0x8000;
    } else if (code == 1) {
      // REMIX for DOUBLE: the stage's songs of REMIXDB.
      if ((players_ & 0x400) != 0) {
        players_ |= 0x820;
        for (int i = 0; i < 4; ++i) {
          const int index = stage_ * 4 + 0x34 + i;
          offered_[i] = index < static_cast<int>(stage_cfg_.songs.size()) ? stage_cfg_.songs[static_cast<std::size_t>(index)]
                                                                         : StageSong{};
        }
      }
    } else if (((players_ & 0x200) != 0 && stage_ > 1) || ((players_ & 0x400) != 0 && (players_ & 0x20) == 0 && stage_ == 1)) {
      // ANOTHER: the songs with the mark play their chart 3 (or 4).
      players_ |= 0x10000;
    }
    std::memset(code_both_, 0, 10);
    break;
  }
  if ((players_ & 0x40) != 0) players_ = (players_ & ~0x3000u) | 0x1000u;
  if (before_players != players_ || before_mods != mods) host_.play_sound(2, 1, false);
}

void Machine::select_event_load(Gl2D& gl) {
  // EVENT, or the code of every song.
  host_.stop_track();
  if (stage_ != 0) {
    bga_color(1, 1);
    draw_bga(gl, bga83_, kStageSplash[stage_ & 3]);
  }
  load_bga(screen_, config_.language == 2 ? "98" : "99");
  load_bga(cards_, "90");
  bga_color(1, 1);
  select_frame_ = 0;
  event_index_ = 0;
  select_phase_ = 9;
  select_mode_ = 0;
  select_choice_ = -1;
  select_last_ = -1;
  for (int i = 0; i < 2; ++i) {
    offered_[i] = i < static_cast<int>(stage_cfg_.songs.size()) ? stage_cfg_.songs[static_cast<std::size_t>(i)] : StageSong{};
  }
}

void Machine::select_event(Gl2D& gl) {
  // Two songs on top, the arrows to move the list below (layers 34 and 35).
  const int seconds = 0x3c - static_cast<int>(since_reset_ / 0xf0);
  const bool event = config_.game_mode == 1;
  draw_bga(gl, screen_, kModeText[select_mode_]);
  draw_wave(gl);
  for (int i = 0; i < 4; ++i) {
    const int t = i == select_choice_ ? select_frame_ % 0x4b : 0;
    const int layer = i < 2 ? offered_[i].cd_id : 0x22 + (i - 2);
    draw_card(gl, kCardX[i], kCardY[i], layer, t);
  }
  gl.color(1, 1, 1, 1);
  for (int s = 0; s < 2; ++s) {
    const int level = offered_[s].level;
    int angle = (level - 1) * -2;
    for (int i = 0; i < level; ++i) {
      const double lift = std::sin(static_cast<double>(angle) * 0.01745333333333334) * 240.0;
      ui_.piece(gl, s % 2 == 0 ? kStarX[s] + 0x5a : kStarX[s] - 0x5a, kStarY[s] + static_cast<int>(lift), kPieceStar);
      angle += 4;
    }
  }
  if (event) {
    // The mark of a DOUBLE chart over each card.
    for (int k = 0; k < 2; ++k) {
      const int index = event_index_ + k;
      if ((index >= 0x1c && index < 0x2c) || (index >= 0x34 && index < 0x3c) || index == 0x3d) {
        gl.color(1, 1, 1, 1);
        ui_.piece(gl, index % 2 != 0 ? 0x23c : 0x20, 0x15e, 0x1c);
      }
    }
  }
  draw_countdown(gl, 0x5a, seconds);
  draw_players(gl);
  draw_modifiers(gl);
  draw_hud(gl);
  if (select_frame_ > 3) {
    for (int player = 0; player < 2; ++player) {
      if ((players_ & (1u << player)) == 0) continue;
      for (int i = 0; i < 4; ++i) {
        if ((pressed_ & kChoicePanels[i] << (player * input::kPlayer2Shift)) != 0) {
          select_frame_ = 0;
          select_last_ = select_choice_;
          select_choice_ = i;
        }
      }
      // Held arrows move the list again every 13 frames, with effect 0x10.
      if (select_frame_ > 0xc) {
        const std::uint32_t held = held_ >> (player * input::kPlayer2Shift);
        if ((select_choice_ == 2 && (held & input::kDownLeft) != 0) || (select_choice_ == 3 && (held & input::kDownRight) != 0)) {
          select_frame_ = 0;
          host_.play_sound(0x10, 4, false);
        }
      }
    }
  }
  const int last = event ? 0x3c : 0x1c;
  const auto entry = [&](int index) {
    return index >= 0 && index < static_cast<int>(stage_cfg_.songs.size()) ? stage_cfg_.songs[static_cast<std::size_t>(index)]
                                                                           : StageSong{};
  };
  if (select_frame_ == 0) {
    host_.stop_track();
    if (select_choice_ == 2) {
      event_index_ -= 2;
      if (event_index_ < 0) event_index_ = last;
    } else if (select_choice_ == 3) {
      event_index_ += 2;
      if (event_index_ > last) event_index_ = 0;
    }
    if (select_choice_ > 1) {
      if (event || event_index_ != 0x1c) {
        offered_[0] = entry(event_index_);
        offered_[1] = entry(event_index_ + 1);
      } else {
        // The last pair of the code's list: the last SINGLE song and the hidden one.
        offered_[0] = entry(27);
        offered_[1] = entry(60);
      }
    }
  } else if (select_choice_ != select_last_ && select_frame_ == 0x1e) {
    host_.stop_track();
    if (select_choice_ == 0 || select_choice_ == 1) host_.play_track(offered_[select_choice_].cd_id + stage_cfg_.offset[1]);
  }
  if ((select_last_ == select_choice_ && select_last_ != -1 && select_choice_ < 2) || seconds < 1) {
    if (select_choice_ == -1 || select_choice_ > 1) select_choice_ = 0;
    song_choice_ = select_choice_;
    since_reset_ = 0;
    select_phase_ = 11;
    select_frame_ = 0;
    // The effect of this call is not in the registers read so far: 4, as the others.
    host_.play_sound(kSoundConfirm, kChannelConfirm, false);
  }
}

void Machine::select_event_start() {
  host_.stop_track();
  const int index = event_index_;
  const StageSong& song = offered_[song_choice_ & 1];
  const bool double_chart = !(index >= 0 && index < 0x1c) && !(index >= 0x2c && index < 0x34) &&
                            !(index == 0x3c && song_choice_ == 0) && config_.game_mode != 0;
  if (double_chart) {
    if ((players_ & 2) != 0) mods_[0] = mods_[1];
    players_ = index >= 0x34 && index < 0x3c ? 0x821 : 0x21;
    chart_ = song.name + "_db";
    chart_flag_ = "-D";
  } else {
    const bool another = (players_ & 0x10000) != 0 && song.flag != 0;
    if (players_ == 3) {
      chart_ = song.name + (another ? "4" : "2");
    } else {
      chart_ = song.name + (another ? "3" : "1");
    }
    chart_flag_ = "-S";
  }
  const StageTrack* t = track(song.cd_id);
  song_bga_ = t != nullptr ? t->bga : std::string();
  show_title(t);
  state_ = kStateSongLoad;
}

void Machine::demo_start(int turn) {
  // One of the first 12 songs of stage.cfg with its chart for two players,
  // "run <song>2.stf -demo <bga>".
  const int index = turn % 12;
  const StageSong song = index >= 0 && index < static_cast<int>(stage_cfg_.songs.size())
                             ? stage_cfg_.songs[static_cast<std::size_t>(index)]
                             : StageSong{};
  const StageTrack* t = track(song.cd_id);
  chart_ = song.name + "2";
  chart_flag_ = "-demo";
  song_bga_ = t != nullptr ? t->bga : std::string();
  players_ = 0x100013;
  title_ready_ = false;
  stage_ = 0;
  if (!game_start()) {
    players_ = 0;
    state_ = kStateChoice;
  }
}

void Machine::song_load_play(Gl2D& gl) {
  // Loads the chart and the BGA, then waits for 1,200 ticks since the choice (5 s);
  // the screen keeps the title.
  if (title_ready_) {
    const Color keep = gl.color();
    gl.color(1, 1, 1, 1);
    gl.quad(title_texture_.id, {0, 480, 0, 0}, {640, 480, 1, 0}, {640, 0, 1, 1}, {0, 0, 0, 1});
    gl.color(keep);
  }
  if (since_reset_ < 0x4b0) return;
  if (!game_start()) {
    // "%-12s - file not found": state 0.
    players_ = 0;
    stage_ = 0;
    state_ = kStateChoice;
  }
}

}  // namespace piu
