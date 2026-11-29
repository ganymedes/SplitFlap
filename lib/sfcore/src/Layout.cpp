#include "Layout.h"

#include "FlapSet.h"

namespace sf {

namespace {

class LineBuilder {
 public:
  LineBuilder(uint8_t width, Align align) : width_(width), align_(align) {}

  std::vector<Line>& lines() { return lines_; }
  Line& current() { return current_; }

  // Ends the current line. `full` means it ended because nothing more fit.
  void push(bool full) {
    Line line(width_, kBlankFlap);
    size_t pad = width_ - current_.size();
    size_t left = align_ == Align::Right ? pad : align_ == Align::Center ? pad / 2 : 0;
    for (size_t i = 0; i < current_.size(); i++) line[left + i] = current_[i];
    lines_.push_back(line);
    current_.clear();
    lastEndedFull_ = full;
  }

  void lineBreak() {
    if (!current_.empty() || !lastEndedFull_) {
      push(false);
    } else {
      lastEndedFull_ = false;  // the line already ended; a second break adds an empty line
    }
  }

  // Word wrap: adds a word (no blanks or breaks in it) to the current line.
  void addWord(const uint8_t* word, size_t len) {
    if (len > width_) {
      if (!current_.empty()) push(true);
      while (len > width_) {
        current_.assign(word, word + width_);
        push(true);
        word += width_;
        len -= width_;
      }
      current_.assign(word, word + len);
      return;
    }
    if (current_.empty()) {
      current_.assign(word, word + len);
    } else if (current_.size() + 1 + len <= width_) {
      current_.push_back(kBlankFlap);
      current_.insert(current_.end(), word, word + len);
    } else {
      push(true);
      current_.assign(word, word + len);
    }
  }

  void finish() {
    if (!current_.empty() || lines_.empty()) push(false);
  }

 private:
  uint8_t width_;
  Align align_;
  std::vector<Line> lines_;
  Line current_;
  bool lastEndedFull_ = false;
};

}  // namespace

std::vector<Line> layoutLines(const std::vector<uint8_t>& flaps, uint8_t width, Align align) {
  if (width == 0) return {};

  LineBuilder b(width, align == Align::None ? Align::Left : align);
  const size_t n = flaps.size();

  if (align == Align::None) {
    for (uint8_t f : flaps) {
      if (f == kLineBreak) {
        b.lineBreak();
        continue;
      }
      b.current().push_back(f);
      if (b.current().size() == width) b.push(true);
    }
  } else {
    size_t i = 0;
    while (i < n) {
      if (flaps[i] == kLineBreak) {
        b.lineBreak();
        i++;
      } else if (flaps[i] == kBlankFlap) {
        i++;
      } else {
        size_t start = i;
        while (i < n && flaps[i] != kBlankFlap && flaps[i] != kLineBreak) i++;
        b.addWord(&flaps[start], i - start);
      }
    }
  }

  b.finish();
  return std::move(b.lines());
}

}  // namespace sf
