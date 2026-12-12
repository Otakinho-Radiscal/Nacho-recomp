// nacho-recomp launcher: the player's avatar in 3D.
//
// Built and drawn with the port's own avatar code (src/avatar): the parts
// come out of the user's AvatarAssetPack.toc as the console's xam builds
// them, and the figure is posed and shaded on the CPU the way the
// dashboard's avatar editor does. All of it on a thread of its own: the UI
// asks for frames and takes the last one done.
//
// The items the game awards (a helicopter, a hat) aren't in the pack: they
// are read from awards/ next to it, where tools/prepare_avatar_awards.py
// puts them, one <asset ID>.strb each.

#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace xe::ui {
class ConsoleAvatarModel;
}

namespace nacho {

class AvatarView {
 public:
  enum class Status { kNone, kBuilding, kReady, kFailed };

  // A frame: RGBA with straight alpha, and where the feet are, |ground| pixels
  // from the top.
  struct Frame {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    double ground = 0;
  };

  // How to draw it: |time| into its idle animation, in seconds; turned by
  // |yaw| radians (0 faces the camera); |wave| 0 to 1 to raise a hand;
  // |zoom| 1 frames the whole figure, up to 6 closer, on |focus|, a height
  // from the soles (0) to the top of the head (1).
  struct Pose {
    double time = 0, yaw = 0, wave = 0, zoom = 1, focus = 0.5;
  };

  AvatarView();
  ~AvatarView();
  AvatarView(const AvatarView&) = delete;
  AvatarView& operator=(const AvatarView&) = delete;

  // The avatar to show: a 1000-byte manifest.bin, built from |pack|, the
  // AvatarAssetPack.toc. Building takes a moment, in the background, and
  // there are no frames until it is done; the same manifest again is kept.
  void Show(const std::filesystem::path& pack, std::vector<uint8_t> manifest);
  Status status() const;
  // Builds the avatar shown again: after the awarded items came, say.
  void Rebuild();
  // How tall the avatar stands, in metres, once it is built.
  double height() const;

  // |manifest| wearing |items| as well (asset IDs), those that fit its body,
  // for trying them on; it isn't saved anywhere. Under a hat the hair is its
  // "(Hat)" cut, as the console's avatar editor wears it; |pack| has the
  // cuts.
  static std::vector<uint8_t> WearItems(const std::filesystem::path& pack, std::vector<uint8_t> manifest,
                                        const std::vector<std::array<uint8_t, 16>>& items);

  // Asks for a frame of |width| x |height|; the newest ask wins.
  void Request(int width, int height, const Pose& pose);
  // The last frame drawn since the last call, if any.
  std::optional<Frame> Take();

 private:
  void Run();

  mutable std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  Status status_ = Status::kNone;
  std::vector<uint8_t> manifest_, wanted_;
  std::shared_ptr<const xe::ui::ConsoleAvatarModel> model_;
  double height_ = 0.0;
  struct Job {
    int width, height;
    Pose pose;
  };
  std::optional<Job> job_;
  std::optional<Frame> done_;
  std::thread thread_;
};

}  // namespace nacho
