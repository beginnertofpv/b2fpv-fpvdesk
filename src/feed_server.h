// fpvDESK: the video for OBS (after Play RX's feed server): a small web server on this computer that sends the
// picture as MJPEG.
//   http://127.0.0.1:PORT/          a page with the picture filling it (OBS: Browser source, or open it in a browser)
//   http://127.0.0.1:PORT/video.mjpg the stream itself (OBS: Media source with "Local file" off, or VLC)
//   http://127.0.0.1:PORT/frame.jpg  one picture
// Other computers on the network reach it too when lan is on (for a stream PC beside the receiver).
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "frame_tap.h"

namespace fpvdesk {

class FeedServer {
public:
  explicit FeedServer(FrameTap &tap) : _tap(tap) {}
  ~FeedServer() { stop(); }
  // False (and error() says why) if the port can't be had.
  bool start(int port, bool lan, int fps = 30, int quality = 85);
  void stop();
  bool running() const { return _running; }
  int port() const { return _port; }
  int clients() const { return _clients; }
  const std::string &error() const { return _error; }
  // http://<this computer>:port/ as another computer on the network would type it ("" if not known)
  std::string lan_url() const;

private:
  FrameTap &_tap;
  std::atomic<bool> _running{false};
  std::atomic<int> _clients{0};
  int _port = 0, _fps = 30, _quality = 85;
  intptr_t _listen = -1;
  std::thread _accept, _encode;
  std::string _error;
  void accept_loop();
  void encode_loop();
  void serve(intptr_t sock);
};

}  // namespace fpvdesk
