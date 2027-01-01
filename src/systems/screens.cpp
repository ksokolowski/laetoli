// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/screens.hpp"
#include "core/word.hpp"


#include "core/places.hpp"
#include "core/timer.hpp"
#include "systems/colour_fades.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/level.hpp"
#include "systems/map_screen.hpp"
#include "systems/motif_screen.hpp"
#include "systems/player_motion.hpp"
#include "systems/sprites.hpp"

#include <algorithm>

namespace systems {
namespace {

using core::wrap16;

constexpr std::size_t kPaletteBytes = 0x300;
constexpr double kRetraceSeconds = 1.0 / 70.086;
constexpr std::size_t kPictureBytes = 64000;
constexpr std::size_t kPresentExtra = 0x10300;  // cs:9090: ds moved on by 0x1030
constexpr std::size_t kPresentExtraBytes = 0x7440;
constexpr std::ptrdiff_t kDataSegmentInProgram = 0xa3f0;
constexpr std::ptrdiff_t kPresentFadeTo = 0xace7;
constexpr int kTitleMusic = 3;
constexpr int kCodeMusic = 1;
constexpr int kTitusColours = 0x10;
constexpr int kTitusHold = 0x46;
constexpr int kAllColours = 0xff;
constexpr int kMenuColours = 0xa0;
constexpr std::uint16_t kTitleWait = 0x10e;
constexpr std::uint16_t kKey1 = 0x27f6, kKey2 = 0x27f7, kKeySpace = 0x282d, kKeyEnter = 0x2810;
constexpr int kMenu2PlaneBytes = 0x1f40;
constexpr std::uint16_t kBackCopy = 0x3f40;
constexpr std::uint16_t kFirstFriend = 0x4f2e;
constexpr int kSlotBytes = 0x12;
constexpr std::uint16_t kWalkAnim = 0x7ba7;
constexpr std::uint16_t kFriendAnim = 0xab4b;
constexpr std::uint16_t kWalkY = 0xa9;


// A step of 2, or onto it from 1 away, which is what's counted.
std::uint8_t towards(std::uint8_t now, std::uint8_t target, int& close) {
    if (target == now) return now;
    const int apart = target > now ? target - now : now - target;
    if (apart < 2) {
        ++close;
        return target;
    }
    return static_cast<std::uint8_t>(target > now ? now + 2 : now - 2);
}

}  // namespace

TitleSequence::TitleSequence(const core::GameFiles& files, const core::ProgramData& data, core::State& s, core::Video& video, std::function<std::uint16_t(int)> code_of, bool from_the_start)
    : files_(files), data_(data), s_(s), video_(video), dac_(kPaletteBytes), code_of_(std::move(code_of)) {
    pictures_.reserve(8);  // what frames_ points at stays put
    if (!from_the_start) {  // back from the demo: cs:0148
        phase_ = Phase::Menu;
        return;
    }
    show_256(files_.unpacked("TITUS"), kTitusColours);
    for (int i = 0; i < kTitusHold; ++i) retrace(&pictures_.back());
    fade_out(&pictures_.back());
}

TitleSequence::~TitleSequence() = default;

bool TitleSequence::reads_keys() const { return phase_ == Phase::Motif && motif_->past_its_first_pass(); }
int TitleSequence::chosen_level() const { return motif_->level(); }
bool TitleSequence::expert() const { return motif_->expert(); }

void TitleSequence::retrace(const std::vector<std::uint8_t>* picture, bool nothing_yet) { frames_.push_back({picture, dac_, nothing_yet, fading_}); }

// cs:919f up to its fade: the mode cleared the card, the colours go black, then the picture.
void TitleSequence::show_256(const std::vector<std::uint8_t>& file, int colours) {
    colours_ = colours;
    blank_.assign(kPictureBytes, 0);
    retrace(&blank_, true);
    std::fill(dac_.begin(), dac_.end(), std::uint8_t{0});
    pictures_.emplace_back(file.begin() + kPaletteBytes, file.begin() + kPaletteBytes + kPictureBytes);
    retrace(&pictures_.back());
    fade_in(&pictures_.back(), file.data());
}

void TitleSequence::fade_in(const std::vector<std::uint8_t>* picture, const std::uint8_t* target) {
    auto whole = std::make_shared<std::vector<std::uint8_t>>(dac_);  // the entries it moves at their target, the rest as they are
    std::copy_n(target, static_cast<std::size_t>(colours_) * 3, whole->begin());
    fading_ = std::move(whole);
    fade_in_colours(dac_, colours_, target, [&] { retrace(picture); });
    fading_ = nullptr;
}

void TitleSequence::fade_out(const std::vector<std::uint8_t>* picture) {
    fading_ = std::make_shared<const std::vector<std::uint8_t>>(dac_);
    fade_out_colours(dac_, colours_, [&] { retrace(picture); });
    fading_ = nullptr;
}

// cs:90de: every byte towards a table, with a retrace each 0x52 bytes. It stops on a pass where nothing came within 2 of its place.
void TitleSequence::fade_present(const std::uint8_t* target) {
    fading_ = std::make_shared<const std::vector<std::uint8_t>>(dac_);
    auto count = dac_[static_cast<std::size_t>(kAllColours - 1) * 3 + 1];  // bl, as cs:919f left it
    std::vector<std::uint8_t> going = dac_;
    for (;;) {
        int close = 0;
        for (std::size_t i = 0; i < kPaletteBytes; ++i) {
            going[i] = towards(going[i], target[i], close);
            if (i % 3 == 2) std::copy_n(going.begin() + static_cast<std::ptrdiff_t>(i) - 2, 3, dac_.begin() + static_cast<std::ptrdiff_t>(i) - 2);  // the card takes an entry at its third byte
            count = static_cast<std::uint8_t>(count + 1);
            if (count >= 0x52) {
                retrace(&pictures_.back());
                count = 0;
            }
        }
        if (close == 0) break;
    }
    fading_ = nullptr;
}

void TitleSequence::begin_present() {
    music_cue_ = kTitleMusic;
    const std::vector<std::uint8_t>& file = files_.unpacked("PRESENT");
    show_256(file, kAllColours);
    std::vector<std::uint8_t> shown = pictures_.back();
    std::copy_n(file.begin() + kPresentExtra, kPresentExtraBytes, shown.begin());
    pictures_.push_back(std::move(shown));
    std::vector<std::uint8_t> target(kPaletteBytes);
    // From the program itself: no level's over it yet in the original, and here one is.
    const std::vector<std::uint8_t>& program = files_.unpacked("PRE2");
    std::copy_n(program.begin() + kDataSegmentInProgram + kPresentFadeTo, kPaletteBytes, target.begin());
    fade_present(target.data());
    fade_out(&pictures_.back());  // cs:0138, on the way to the title
}

// cs:9155: the mode's change, black, the planes, then the fade to what follows them, with zeros for the rest.
void TitleSequence::begin_menu2() {
    const std::vector<std::uint8_t>& file = files_.unpacked("MENU2");
    clear_video_memory(video_);
    s_.front_page = 0;
    s_.back_page = 0x2000;
    picture_ = nullptr;
    retrace(nullptr, true);
    std::fill(dac_.begin(), dac_.end(), std::uint8_t{0});
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kMenu2PlaneBytes; ++i) {
            video_.vram.at(plane, static_cast<std::uint16_t>(i)) = file[static_cast<std::size_t>(plane) * kMenu2PlaneBytes + static_cast<std::size_t>(i)];
        }
    }
    std::vector<std::uint8_t> target(kPaletteBytes);
    std::copy_n(file.begin() + std::ptrdiff_t{4} * kMenu2PlaneBytes, 48, target.begin());
    fade_in(nullptr, target.data());
}

// cs:8f2d's start.
void TitleSequence::begin_walk() {
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kMenu2PlaneBytes; ++i) video_.vram.at(plane, static_cast<std::uint16_t>(kBackCopy + i)) = video_.vram.at(plane, static_cast<std::uint16_t>(i));
    }
    core::Records& r = s_.records;
    r.set_b(core::place::kPaletteGoingDark, 0);
    r.set_b(core::place::kPaletteGoingLight, 1);
    r.set_b(core::place::kPaletteStep, 0);
    s_.fine_y = 0;
    s_.camera_col = 0;
    s_.camera_row = 0;
    s_.player_x = 0;
    s_.player_y = kWalkY;
    s_.facing_word = 0;
    s_.speed_x = 0;
    s_.anim_position = kWalkAnim;
    r.set_w(kFirstFriend, 0x30);
    r.set_w(kFirstFriend + 2, kWalkY);
    r.set_w(kFirstFriend + 9, 0);
    r.set_w(kFirstFriend + 6, 0);
    r.set_w(kFirstFriend + 0xc, kFriendAnim);
    s_.has_glider = 0;
    walk_steps_ = 0;
}

// cs:9047.
void TitleSequence::next_frame_of(std::uint16_t slot) {
    core::Records& r = s_.records;
    auto at = r.w(wrap16(slot + 0xc));
    auto entry = data_.word(at);
    if ((entry & 0x8000) != 0) {
        at = wrap16(at + entry);
        entry = data_.word(at);
    }
    const auto high = static_cast<std::uint16_t>((r.b(wrap16(slot + 9)) & 0x80) << 8);
    r.set_w(wrap16(slot + 4), static_cast<std::uint16_t>(((entry & 0x1fff) + 0x138) | high));
    r.set_w(wrap16(slot + 0xc), wrap16(at + 2));
}

// cs:9071, then the sprites, then cs:44fb.
void TitleSequence::draw_walk() {
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kMenu2PlaneBytes; ++i) {
            video_.vram.at(plane, static_cast<std::uint16_t>(s_.back_page + i)) = video_.vram.at(plane, static_cast<std::uint16_t>(kBackCopy + i));
        }
    }
    core::Scene& scene = video_.scene;
    scene.kept_sprites.clear();
    scene.sprites_page = s_.back_page;
    scene.keeping_sprites = true;
    mark_sprites(s_, data_);
    scene.keeping_sprites = false;
    card_start_ = s_.front_page;
    flip_pages(s_);
    page_seconds_ = core::ticks_to_seconds(core::kTicksPerFrame);
    pass_time(page_seconds_);
    recorded_ = true;
}

core::IndexedFrame TitleSequence::walk_back() const { return frame_from(video_.vram, kBackCopy); }

void TitleSequence::step_walk_in() {
    ++walk_steps_;
    show_anim_entry(s_, data_, s_.anim_position);
    next_frame_of(kFirstFriend);
    draw_walk();
    s_.player_x = wrap16(s_.player_x + 5);
    core::Records& r = s_.records;
    r.set_w(kFirstFriend, wrap16(r.w(kFirstFriend) + ((walk_steps_ & 3) != 0 ? 5 : 4)));
    if ((s_.sprite_frame & 0x2000) == 0) begin_walk_out();
}

// cs:8fc5: the three friends turn and run back after it, bouncing.
void TitleSequence::begin_walk_out() {
    core::Records& r = s_.records;
    r.set_w(kFirstFriend + 9, 0xffff);
    r.set_w(kFirstFriend + 0xe, 0);
    s_.facing_word = 0xffff;
    for (int i = 0; i < 0x7e; ++i) r.set_b(wrap16(kFirstFriend + kSlotBytes + i), r.b(wrap16(kFirstFriend + i)));
    for (std::size_t i = 0; i < 4; ++i) {  // the copy runs on into the slots the state holds apart
        s_.trail[i] = {r.w(kFirstFriend), r.w(kFirstFriend + 2), r.w(kFirstFriend + 4)};
    }
    std::uint16_t x = s_.player_x;
    std::uint16_t y = s_.player_y;
    for (int i = 0; i < 3; ++i) {
        x = wrap16(x + 0x1e);
        y = wrap16(y - 3);
        const auto slot = static_cast<std::uint16_t>(kFirstFriend + i * kSlotBytes);
        r.set_w(slot, x);
        r.set_w(wrap16(slot + 2), y);
    }
    phase_ = Phase::WalkOut;
}

void TitleSequence::step_walk_out() {
    core::Records& r = s_.records;
    show_anim_entry(s_, data_, s_.anim_position);
    for (int i = 0; i < 3; ++i) {
        const auto slot = static_cast<std::uint16_t>(kFirstFriend + i * kSlotBytes);
        r.set_w(slot, wrap16(r.w(slot) - 5));
        next_frame_of(slot);
        if (r.w(wrap16(slot + 2)) > kWalkY) r.set_w(wrap16(slot + 0xe), wrap16(-core::as_signed(r.w(wrap16(slot + 0xe)))));
        r.set_w(wrap16(slot + 0xe), wrap16(r.w(wrap16(slot + 0xe)) + 8));
        r.set_w(wrap16(slot + 2), wrap16(r.w(wrap16(slot + 2)) + core::sar4(r.w(wrap16(slot + 0xe)))));
    }
    draw_walk();
    s_.player_x = wrap16(s_.player_x - 7);
    if (core::as_signed(s_.player_x) < 0) {
        phase_ = Phase::Over;
        frames_.clear();
        next_frame_ = 0;
        fade_out(nullptr);
    }
}

void TitleSequence::pass_time(double seconds) {
    owed_ticks_ += seconds * core::kTicksPerSecond;
    const int ticks = static_cast<int>(owed_ticks_);
    owed_ticks_ -= ticks;
    core::advance_timer(s_, ticks);
}

// cs:8e7b: 1 or 2, Enter or Space, or the clock running out.
TitleSequence::Step TitleSequence::step_menu_wait() {
    const core::Records& r = s_.records;
    recorded_ = false;
    page_seconds_ = core::ticks_to_seconds(1);
    pass_time(page_seconds_);
    if (r.b(kKey1) != 0 || r.b(kKeySpace) != 0 || r.b(kKeyEnter) != 0) {
        begin_motif(false);
        return step();
    }
    if (r.b(kKey2) != 0) {
        begin_motif(true);
        return step();
    }
    if (s_.clock_low < kTitleWait) return Step::Running;
    frames_.clear();
    next_frame_ = 0;
    fade_out(&pictures_.back());
    phase_ = Phase::MenuOut;
    return Step::Running;
}

TitleSequence::Step TitleSequence::next_phase() {
    frames_.clear();
    next_frame_ = 0;
    fade_colours_ = nullptr;  // a phase that doesn't step through frames shows no fade
    switch (phase_) {
        case Phase::Present:
            begin_present();
            phase_ = Phase::Menu;
            break;
        case Phase::Menu:
            std::fill(dac_.begin(), dac_.end(), std::uint8_t{0});
            show_256(files_.unpacked("MENU"), kMenuColours);
            s_.clock_low = 0;
            s_.clock_high = 0;
            phase_ = Phase::MenuWait;
            break;
        case Phase::MenuWait:
            return step_menu_wait();
        case Phase::MenuOut:
            begin_menu2();
            phase_ = Phase::Menu2;
            break;
        case Phase::Menu2:
            begin_walk();
            phase_ = Phase::WalkIn;
            step_walk_in();
            return Step::Running;
        case Phase::WalkIn:
            step_walk_in();
            return Step::Running;
        case Phase::WalkOut:
            step_walk_out();
            return Step::Running;
        case Phase::Over:
            return Step::Demo;
        case Phase::Motif:
            step_motif();
            return Step::Running;
        case Phase::MotifOut:
            if (motif_->asked_for_a_code() && !motif_->code_taken()) {  // cs:8ef6: nothing entered, so the title again
                phase_ = Phase::Menu;
                return next_phase();
            }
            return Step::Game;
    }
    return step();
}

TitleSequence::Step TitleSequence::step() {
    if (next_frame_ >= frames_.size()) return next_phase();
    const Frame& frame = frames_[next_frame_++];
    picture_ = phase_ == Phase::MotifOut ? &motif_->picture() : frame.picture;
    shown_colours_ = frame.colours;
    fade_colours_ = frame.fade_colours;
    nothing_yet_ = frame.nothing_yet;
    card_start_ = chunky() && phase_ != Phase::MotifOut ? 0 : s_.front_page;
    if (phase_ == Phase::MotifOut) card_start_ = motif_->start();
    recorded_ = true;
    page_seconds_ = kRetraceSeconds;
    pass_time(page_seconds_);
    return Step::Running;
}

// cs:96d5's start.
void TitleSequence::begin_motif(bool password) {
    // cs:9985 reads the key last seen on its first page. In the original, MOTIF's load at cs:96d5 comes first, and on a real machine a press
    // is over by then, as the gate's captures show: 2 held 40 ms is let go there, held 300 ms it's typed. Ours loads at once, so it'd be typed.
    s_.any_key = 0;
    music_cue_ = kCodeMusic;
    clear_video_memory(video_);
    s_.front_page = 0;
    s_.back_page = 0x2000;
    motif_ = std::make_unique<MotifScreen>(files_, s_, video_, code_of_, password);
    std::fill(dac_.begin(), dac_.end(), std::uint8_t{63});  // the mode's own, of which only the fade's length matters
    std::copy(motif_->colours().begin(), motif_->colours().end(), dac_.begin());
    shown_colours_ = dac_;
    fade_colours_ = nullptr;
    picture_ = &motif_->picture();
    frames_.clear();
    next_frame_ = 0;
    phase_ = Phase::Motif;
    colours_ = kMenuColours;
}

// A pass, from one retrace to the next, and the fade once it's over.
void TitleSequence::step_motif() {
    if (motif_->step()) {
        card_start_ = motif_->start();
        recorded_ = true;
        nothing_yet_ = false;
        page_seconds_ = kRetraceSeconds;
        pass_time(page_seconds_);
        return;
    }
    frames_.clear();
    next_frame_ = 0;
    fade_out(&motif_->picture());
    phase_ = Phase::MotifOut;
    step();
}

}  // namespace systems
