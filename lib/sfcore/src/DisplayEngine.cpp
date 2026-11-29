#include "DisplayEngine.h"

#include <string.h>

namespace sf {

bool operator==(const Content& a, const Content& b) {
  return a.kind == b.kind && a.text == b.text && a.align == b.align;
}

std::string ipAddressText(const std::string& ip, uint8_t width) {
  if (ip.size() <= width) return ip;
  const bool numberPerPage = width < 8;  // "255.255." needs 8 flaps
  std::string out;
  int dots = 0;
  for (size_t i = 0; i < ip.size(); i++) {
    out += ip[i];
    if (ip[i] != '.' || i + 1 == ip.size()) continue;
    dots++;
    if (numberPerPage || dots == 2) out += '|';
  }
  return out;
}

void DisplayEngine::setWidth(uint8_t width) {
  if (width == 0) width = 1;
  if (width != width_) {
    width_ = width;
    restart_ = true;
  }
}

void DisplayEngine::setFlapSet(FlapSetVariant variant) {
  if (variant != flapSet_) {
    flapSet_ = variant;
    restart_ = true;
  }
}

void DisplayEngine::setPageMs(uint32_t ms) { pageMs_ = ms ? ms : 1; }

void DisplayEngine::show(const Content& content, uint32_t nowMs) {
  permanent_ = content;
  temporaryActive_ = false;
  restartPages(nowMs);
}

void DisplayEngine::showFor(const Content& content, uint32_t seconds, uint32_t nowMs) {
  if (seconds == 0) {
    show(content, nowMs);
    return;
  }
  temporary_ = content;
  temporaryActive_ = true;
  temporaryStartMs_ = nowMs;
  temporaryMs_ = seconds * 1000u;
  restartPages(nowMs);
}

uint32_t DisplayEngine::temporaryLeftMs(uint32_t nowMs) const {
  if (!temporaryActive_) return 0;
  uint32_t elapsed = nowMs - temporaryStartMs_;
  return elapsed >= temporaryMs_ ? 0 : temporaryMs_ - elapsed;
}

void DisplayEngine::restartPages(uint32_t nowMs) {
  restart_ = true;
  pageStartMs_ = nowMs;
}

std::vector<Line> DisplayEngine::render(const Content& content, uint8_t width, FlapSetVariant variant,
                                        const struct tm* localTime) {
  std::string text;
  Align align = content.align;
  if (content.kind == ContentKind::Clock) {
    if (localTime) {
      char buf[160];
      size_t n = content.text.empty() ? 0 : strftime(buf, sizeof(buf), content.text.c_str(), localTime);
      text.assign(buf, n);  // 0 if empty or too long: blank
    } else {
      text = kNoTimeText;
      align = Align::Center;
    }
  } else {
    text = content.text;
  }
  return layoutLines(textToFlaps(text.data(), text.size(), variant), width, align);
}

bool DisplayEngine::update(uint32_t nowMs, const struct tm* localTime) {
  if (temporaryActive_ && nowMs - temporaryStartMs_ >= temporaryMs_) {
    temporaryActive_ = false;
    restartPages(nowMs);
  }

  std::vector<Line> pages = render(active(), width_, flapSet_, localTime);
  if (restart_) {
    page_ = 0;
    pageStartMs_ = nowMs;
    restart_ = false;
  } else if (pages.size() > 1 && nowMs - pageStartMs_ >= pageMs_) {
    page_ = (page_ + 1) % pages.size();
    pageStartMs_ = nowMs;
  }
  if (page_ >= pages.size()) page_ = 0;  // a clock's text got shorter
  pages_.swap(pages);

  const std::vector<uint8_t>& next = pages_.empty() ? std::vector<uint8_t>(width_, kBlankFlap) : pages_[page_];
  if (shownOnce_ && next == line_) return false;
  line_ = next;
  shownOnce_ = true;
  return true;
}

}  // namespace sf
