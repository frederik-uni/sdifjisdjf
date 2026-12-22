#pragma once
namespace phonevideo {
struct EncoderRecovery {
 unsigned failures=0, restarts=0;
 enum class Action { wait, restart, stop };
 Action failed() noexcept { if(++failures<3)return Action::wait; failures=0; if(restarts>=2)return Action::stop; ++restarts; return Action::restart; }
 void success() noexcept { failures=0; }
};
}
