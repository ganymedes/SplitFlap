#pragma once

// Decides what the display shows: a text or a clock, permanent or for a few
// seconds, split into pages that change every few seconds.

#include <stdint.h>
#include <time.h>

#include <string>
#include <vector>

#include "FlapSet.h"
#include "Layout.h"

namespace sf {

enum class ContentKind : uint8_t { Text, Clock };

struct Content {
  ContentKind kind = ContentKind::Text;
  std::string text;  // the text, or a strftime format for a clock ("%H:%M")
  Align align = Align::Center;
};

bool operator==(const Content& a, const Content& b);

// Shown by a clock until the time is known.
constexpr const char* kNoTimeText = "NO TIME";

// A text that shows an IP address ("172.16.11.226") on a display `width`
// flaps wide: as it is if it fits, else in two pages after the second number
// ("172.16.|11.226"), or one number per page if the display has fewer than
// 8 flaps ("172.|16.|11.|226").
std::string ipAddressText(const std::string& ip, uint8_t width);

class DisplayEngine {
 public:
  void setWidth(uint8_t width);
  void setFlapSet(FlapSetVariant variant);
  void setPageMs(uint32_t ms);

  uint8_t width() const { return width_; }
  FlapSetVariant flapSet() const { return flapSet_; }

  // Shows content until something else is shown.
  void show(const Content& content, uint32_t nowMs);

  // Shows content for `seconds`, then goes back to what was shown before.
  void showFor(const Content& content, uint32_t seconds, uint32_t nowMs);

  // Recomputes what to show. `localTime` is nullptr while the time is unknown.
  // Returns true if line() changed since the last call (and on the first call).
  bool update(uint32_t nowMs, const struct tm* localTime);

  // The flaps to show now, width() of them.
  const std::vector<uint8_t>& line() const { return line_; }

  const Content& permanent() const { return permanent_; }
  bool temporaryActive() const { return temporaryActive_; }
  const Content& temporary() const { return temporary_; }
  uint32_t temporaryLeftMs(uint32_t nowMs) const;
  const std::vector<Line>& pages() const { return pages_; }
  size_t pageIndex() const { return page_; }

  // The pages content gives at this width and flap set (for previews).
  static std::vector<Line> render(const Content& content, uint8_t width, FlapSetVariant variant,
                                  const struct tm* localTime);

 private:
  const Content& active() const { return temporaryActive_ ? temporary_ : permanent_; }
  void restartPages(uint32_t nowMs);

  uint8_t width_ = 10;
  FlapSetVariant flapSet_ = FlapSetVariant::Umlauts;
  uint32_t pageMs_ = 6000;

  Content permanent_;
  Content temporary_;
  bool temporaryActive_ = false;
  uint32_t temporaryStartMs_ = 0;
  uint32_t temporaryMs_ = 0;

  std::vector<Line> pages_;
  size_t page_ = 0;
  uint32_t pageStartMs_ = 0;
  bool restart_ = true;  // start again at page 0 on the next update

  std::vector<uint8_t> line_;
  bool shownOnce_ = false;
};

}  // namespace sf
