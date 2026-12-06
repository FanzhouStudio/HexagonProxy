#pragma once

#include <memory>

class QString;

namespace hexagon {

class PetVoice {
  public:
    PetVoice();
    ~PetVoice();
    PetVoice(const PetVoice &) = delete;
    PetVoice &operator=(const PetVoice &) = delete;

    void speak(const QString &text);
    void stop();
    void setMuted(bool muted);
    bool isSpeaking() const;

  private:
    struct State;
    std::shared_ptr<State> state;
};

} // namespace hexagon
