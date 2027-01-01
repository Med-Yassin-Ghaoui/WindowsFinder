#pragma once
#include "camera.h"

namespace preview {
// Created on the load worker. Only the accepted request may call start().
class Player {
    struct State;
    std::unique_ptr<State> s;
public:
    Player();
    ~Player();
    void open(const std::filesystem::path& path,bool audioOnly);
    static void shutdownWorker();
    void start();
    void stop();
    void toggle();
    void mute();
    void seek(double fraction);
    bool paused() const;
    bool muted() const;
    double duration() const;
    double position() const;
    bool tick(camera::Frame& frame,std::string& error);
};
}
