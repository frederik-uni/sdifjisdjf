#include "SceneReport.h"
#include "SceneJson.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
namespace scenereport {
namespace {
using Clock = std::chrono::steady_clock;
constexpr unsigned maxMaterials = 128, maxObjects = 48, maxLights = 128, maxVisited = 4096;
std::atomic<bool> pending = false;
std::mutex lock;
std::string latest;
Clock::time_point collected{};

std::string color(const RE::NiColor& c) { return triple(c.red, c.green, c.blue); }
std::string vector(const RE::NiPoint3& p) { return triple(p.x, p.y, p.z); }
const char* textureName(const RE::NiSourceTexture* texture) { return texture ? texture->name.c_str() : nullptr; }

// One geometry's lighting material. Empty when it uses another shader type or was already listed.
std::string material(RE::BSGeometry& geometry, std::unordered_set<const void*>& seen) {
    auto* property = netimmerse_cast<RE::BSLightingShaderProperty*>(geometry.GetGeometryRuntimeData().shaderProperty.get());
    if (!property || !property->material || property->material->GetType() != RE::BSShaderMaterial::Type::kLighting) return {};
    const auto* base = static_cast<const RE::BSLightingShaderMaterialBase*>(property->material);
    if (!seen.insert(base).second) return {};
    std::string out = "{\"geometry\":" + quoted(geometry.name.c_str());
    out += std::format(",\"feature\":{},\"flags\":\"{:016x}\"", static_cast<int>(base->GetFeature()), property->flags.underlying());
    out += ",\"diffuse\":" + quoted(textureName(base->diffuseTexture.get()));
    out += ",\"normal\":" + quoted(textureName(base->normalTexture.get()));
    out += ",\"specularColor\":" + color(base->specularColor) + ",\"specularPower\":" + number(base->specularPower);
    out += ",\"specularScale\":" + number(base->specularColorScale) + ",\"alpha\":" + number(base->materialAlpha);
    out += ",\"rimLight\":" + number(base->rimLightPower) + ",\"subsurface\":" + number(base->subSurfaceLightRolloff);
    if (property->emissiveColor) out += ",\"emissive\":" + color(*property->emissiveColor) + ",\"emissiveScale\":" + number(property->emissiveMult);
    return out + '}';
}

std::string light(const RE::BSLight& entry, const char* kind) {
    const auto* source = entry.light.get();
    if (!source) return {};
    const auto& data = source->GetLightRuntimeData();
    std::string out = std::string("{\"kind\":\"") + kind + "\",\"name\":" + quoted(source->name.c_str());
    out += ",\"position\":" + vector(source->world.translate) + ",\"radius\":" + number(data.radius.x);
    out += ",\"diffuse\":" + color(data.diffuse) + ",\"ambient\":" + color(data.ambient) + ",\"fade\":" + number(data.fade);
    // The full rotation lets the emission axis be checked against the game.
    out += ",\"rotation\":[";
    for (int row = 0; row < 3; ++row) {
        const auto& r = source->world.rotate.entry[row];
        if (row) out += ',';
        out += triple(r[0], r[1], r[2]);
    }
    return out + "]}";
}

std::string materials(RE::PlayerCharacter& player) {
    std::string out;
    std::unordered_set<const void*> seen;
    unsigned count = 0;
    const auto object = [&](RE::TESObjectREFR& ref, bool aimed) {
        auto* root = ref.Get3D();
        if (!root) return;
        RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geometry) {
            if (count >= maxMaterials) return RE::BSVisit::BSVisitControl::kStop;
            if (geometry) {
                if (auto text = material(*geometry, seen); !text.empty()) {
                    if (count++) out += ',';
                    out += std::format("{{\"object\":{},\"aimed\":{},\"material\":", ref.GetFormID(), aimed) + text + '}';
                }
            }
            return RE::BSVisit::BSVisitControl::kContinue;
        });
    };
    RE::TESObjectREFR* aimed = nullptr;
    RE::NiPointer<RE::TESObjectREFR> target;
    if (auto* pick = RE::CrosshairPickData::GetSingleton()) target = pick->GetActiveTarget().get();
    if (target) { aimed = target.get(); object(*aimed, true); }
    if (auto* tes = RE::TES::GetSingleton()) {
        unsigned visited = 0, objects = 0;
        tes->ForEachReferenceInRange(&player, 1024.f, [&](RE::TESObjectREFR* ref) {
            using Result = RE::BSContainer::ForEachResult;
            if (++visited > maxVisited || objects >= maxObjects || count >= maxMaterials) return Result::kStop;
            if (ref && ref != aimed && ref != &player && ref->Get3D()) { ++objects; object(*ref, false); }
            return Result::kContinue;
        });
    }
    return out;
}

std::string lights() {
    std::string out;
    unsigned count = 0;
    const auto add = [&](const RE::BSLight* entry, const char* kind) {
        if (!entry || count >= maxLights) return;
        if (auto text = light(*entry, kind); !text.empty()) { if (count++) out += ','; out += text; }
    };
    if (auto* node = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0]) {
        const auto& scene = node->GetRuntimeData();
        add(scene.sunLight, "sun");
        for (const auto& entry : scene.activeShadowLights) add(entry.get(), "shadow");
        for (const auto& entry : scene.activeLights) add(entry.get(), "light");
    }
    return out;
}

std::string ambient() {
    const auto* sky = RE::Sky::GetSingleton();
    if (!sky) return "null";
    std::string out = "[";
    for (int axis = 0; axis < 3; ++axis)
        for (int side = 0; side < 2; ++side) {
            if (axis || side) out += ',';
            out += color(sky->directionalAmbientColors[axis][side]);
        }
    return out + ']';
}

void collect() {
    auto* player = RE::PlayerCharacter::GetSingleton();
    std::string text;
    if (player && player->GetParentCell()) {
        text = "{\"schema\":1,\"player\":" + vector(player->GetPosition()) + ",\"materials\":[" + materials(*player) + "],\"lights\":[" + lights() + "],\"directionalAmbient\":" + ambient() + '}';
    }
    std::lock_guard guard(lock);
    latest = std::move(text);
    collected = Clock::now();
}
}
std::string request() {
    {
        std::lock_guard guard(lock);
        if (!latest.empty() && Clock::now() - collected < std::chrono::seconds(2)) return latest;
    }
    if (pending.exchange(true)) return "null";
    const auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) { pending = false; return "null"; }
    try {
        tasks->AddTask([] {
            try { collect(); } catch (...) { std::lock_guard guard(lock); latest.clear(); }
            pending = false;
        });
    } catch (...) { pending = false; }
    return "null";
}
}
