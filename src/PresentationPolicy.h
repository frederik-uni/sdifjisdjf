#pragma once
namespace presentationpolicy {
// Only legacy blt swap chains are eligible. Flip chains require buffer rotation.
constexpr bool suppress(bool enabled,bool independent,bool active,bool black,bool fresh,bool copied,bool legacy,bool windowed,bool heartbeatDue) noexcept {
    return enabled&&independent&&active&&black&&fresh&&copied&&legacy&&windowed&&!heartbeatDue;
}
}
