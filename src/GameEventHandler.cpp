#include "NativePhone.h"
#include "WorldSignals.h"
#include "FramePacer.h"
#include "GameEventHandler.h"
#include "Hooks.h"
#include "firstperson/Install.h"
#include <detours/detours.h>
#include <DirectXMath.h>
#include "EyeProfileRuntime.h"
#include <REL/Relocation.h>
#pragma warning(disable : 4189)
#define M_PI 3.1415926535897932384626433832795f
static bool patched = false;
std::atomic<int32_t> in_draw_call = 0;
// Set during the second eye's pass, which the game presents itself.
std::atomic<bool> in_second_eye = false;
namespace plugin {
    auto orig_SetFrameBufferMatricesHook = (void (*)(void *t, uint64_t arg2)) nullptr;
    DirectX::XMMATRIX viewcache;
    DirectX::XMMATRIX projcache;
    bool copy_to_cache = true;
    bool restore_from_cache = false;
    bool replace_projection_matrix = true;
    bool renderLeft = true;
    std::array<float,4> pairHead{1,0,0,0};
    std::array<float,3> pairPosition{}; // metres, X right, Y up, Z back
    constexpr float unitsPerMetre=69.99125f;
    // The upstream renderLeft phase applies +X camera position, i.e. physical right eye.
    thread_local bool skyOnly = false;
    auto garbage_mutex = std::recursive_mutex();
    auto orig_SkySetupGeometry = (void (*)(RE::BSShader* s,RE::BSRenderPass* pass, uint32_t flags)) nullptr;
    auto orig_SkyRestoreGeometry = (void (*)(RE::BSShader *s, RE::BSRenderPass *pass, uint32_t flags)) nullptr;
    uint32_t initial_frame = 0xffffffff;
    void SetFrameBufferMatricesHook(void *t, uint64_t arg2) {
        DirectX::XMMATRIX *view = (DirectX::XMMATRIX *) REL::RelocationID(524875, 388922).address();
        DirectX::XMMATRIX *proj = &view[1];
        DirectX::XMMATRIX *viewproj = &view[2];
        DirectX::XMMATRIX *viewprojunj = &view[3];
        DirectX::XMMATRIX *prevviewprojunj = &view[4];
        DirectX::XMMATRIX *projunj = &view[5];
        DirectX::XMMATRIX *projunjinv = &view[6];
        DirectX::XMMATRIX *viewinv = &view[7];
        DirectX::XMMATRIX *projinv = &view[8];
        DirectX::XMMATRIX *viewprojinv = &view[9];
        //DirectX::XMMATRIX *viewproj = (DirectX::XMMATRIX *) (REL::RelocationID(524884, 388931).address());
        float oldmatrices[16 * 10];
        memcpy(oldmatrices, view, 640);
        if (copy_to_cache) {
            viewcache = *view;
            projcache = *proj;
        }
        if (restore_from_cache) {
            *view = viewcache;
            *proj = projcache;
            *viewproj = XMMatrixMultiply(viewcache, projcache);
        }

        if (!RE::BSGraphics::Renderer::GetSingleton()) {
            memcpy(view, oldmatrices, sizeof(oldmatrices));
            return orig_SetFrameBufferMatricesHook(t, arg2);
        }

        auto size = RE::BSGraphics::Renderer::GetSingleton()->GetScreenSize();

        if (!size.width || !size.height) {
            memcpy(view, oldmatrices, sizeof(oldmatrices));
            return orig_SetFrameBufferMatricesHook(t, arg2);
        }
        float aspectRatio = ((float) size.width) / ((float) size.height);
        const auto profile = pairProfile.load();
        const auto& eye = renderLeft ? profile->right : profile->left;
        if (replace_projection_matrix && (!skyOnly || eyeprofile::rotated(eye) || pairHead[0]<0.99999f || profile->overscan>0)) {
            DirectX::XMMATRIX newview;
            DirectX::XMMATRIX newproj;
            DirectX::XMMATRIX newviewproj;
            {
                DirectX::XMMATRIX *view_in = view;
                DirectX::XMMATRIX *proj_in = proj;
                auto original_vfov = atanf(1.0f / proj_in->r[1].m128_f32[1]) * 2.0f;
                auto original_nZ = proj_in->r[3].m128_f32[2] / (-proj_in->r[2].m128_f32[2]);
                auto original_fZ = ((proj_in->r[2].m128_f32[2] * original_nZ) / (proj_in->r[2].m128_f32[2] - 1.0f));
                if (!std::isfinite(original_vfov) || !std::isfinite(original_nZ) || !std::isfinite(original_fZ) ||
                    original_nZ <= 0 || original_fZ <= original_nZ || original_vfov <= 0 || original_vfov >= M_PI) {
                    memcpy(view, oldmatrices, sizeof(oldmatrices));
                    return orig_SetFrameBufferMatricesHook(t, arg2);
                }
                float nZ = original_nZ;
                float fZ = original_fZ;
                float vFov = eye.hfov == 0 ? original_vfov : eyeprofile::verticalFov(eye.hfov, aspectRatio);
                const float baseWidth = 2.0f * nZ * tanf(vFov / 2.0f) * aspectRatio;
                // Overscan widens the rendered frustum; the phone crops the same factor.
                float viewHeight = 2.0f * nZ * tanf(vFov / 2.0f) * (1.0f + profile->overscan);
                float viewWidth = viewHeight * aspectRatio;
                float shift = renderLeft ? (profile->separation / 2.0f) : (-profile->separation / 2.0f);
                float frustum_shift = skyOnly ? 0.0f : (renderLeft ? (profile->convergence * baseWidth) : -(profile->convergence * baseWidth));
                float left_left = -viewWidth / 2.0f - (frustum_shift);
                float left_right = viewWidth / 2.0f - (frustum_shift);
                float left_bottom = -viewHeight / 2.0f;
                float left_top = viewHeight / 2.0f;
                // Row-vector convention: camera-local translation followed by inverse eye rotation.
                // Positive yaw looks right; positive pitch looks up; positive roll follows DirectX.
                const auto eyeOffset = skyOnly ? DirectX::XMMatrixIdentity() :
                    DirectX::XMMatrixTranslation(-(shift + eye.x), -eye.y, -eye.z);
                const auto eyeRotation = DirectX::XMMatrixRotationRollPitchYaw(
                    -DirectX::XMConvertToRadians(eye.pitch), DirectX::XMConvertToRadians(eye.yaw),
                    DirectX::XMConvertToRadians(eye.roll));
                const auto head=DirectX::XMMatrixRotationQuaternion(DirectX::XMVectorSet(-pairHead[1],-pairHead[2],pairHead[3],pairHead[0]));
                // Move in the recentered frame before applying head rotation; the sky stays at infinity.
                const auto headOffset = skyOnly ? DirectX::XMMatrixIdentity() :
                    DirectX::XMMatrixTranslation(-pairPosition[0]*unitsPerMetre, -pairPosition[1]*unitsPerMetre, pairPosition[2]*unitsPerMetre);
                newview = XMMatrixMultiply(XMMatrixMultiply(XMMatrixMultiply(XMMatrixMultiply(*view_in, headOffset), DirectX::XMMatrixTranspose(head)), eyeOffset), DirectX::XMMatrixTranspose(eyeRotation));
                newproj = DirectX::XMMatrixPerspectiveOffCenterLH(left_left, left_right, left_bottom, left_top, nZ, fZ);
                newviewproj = XMMatrixMultiply(newview, newproj);
                if (!skyOnly) { DirectX::XMFLOAT4X4 m; DirectX::XMStoreFloat4x4(&m,newviewproj); std::array<float,16> flat{}; std::memcpy(flat.data(), &m, sizeof(m));
                    // The engine view is camera-relative; publish matrices for absolute world positions.
                    std::array<float,16> viewFlat{}, engineView{}; DirectX::XMStoreFloat4x4(&m,newview); std::memcpy(viewFlat.data(), &m, sizeof(m)); DirectX::XMStoreFloat4x4(&m,*view_in); std::memcpy(engineView.data(), &m, sizeof(m));
                    cameramath::Vec3 anchor{};
                    if (cameramath::cameraRelative(engineView)) { const auto pos = RE::BSGraphics::RendererShadowState::GetSingleton()->GetRuntimeData().posAdjust.getEye(); anchor = {pos.x, pos.y, pos.z}; }
                    const auto camera = cameramath::fromView(viewFlat, anchor, {left_left/nZ, left_right/nZ, left_bottom/nZ, left_top/nZ});
                    worldsignals::publishProjection(renderLeft,cameramath::anchored(flat,anchor),nZ,fZ,camera); }
                *viewprojunj = newviewproj;
                *prevviewprojunj = newviewproj;
                *projunj = newproj;
                *projunjinv = newproj;
                *projunjinv = DirectX::XMMatrixTranspose(*projunjinv);
                *viewinv = newview;
                *viewinv = DirectX::XMMatrixTranspose(*viewinv);
                *projinv = newproj;
                *projinv = DirectX::XMMatrixTranspose(*projinv);
                *viewprojinv = newviewproj;
                *viewprojinv = DirectX::XMMatrixTranspose(*viewprojinv);
                *view = newview;
                *proj = newproj;
                *viewproj = newviewproj;
            }
            orig_SetFrameBufferMatricesHook(t, arg2);
            memcpy(view, oldmatrices, 640);
        } else {
            orig_SetFrameBufferMatricesHook(t, arg2);
            memcpy(view, oldmatrices, sizeof(oldmatrices));
            return;
        }
    }
    auto orig_SceneUpdateD = (void (*)(uint32_t a)) nullptr;
    void SceneUpdateD(uint32_t a) {
        if (replace_projection_matrix == true) {
            if (renderLeft == true) {
                return;
            } else {
                orig_SceneUpdateD(a);
            }
        }
    }
    auto orig_SceneUpdateC = (void (*)(uint32_t a)) nullptr;
    void SceneUpdateC(uint32_t a) {
        if (replace_projection_matrix == true) {
            if (renderLeft == true) {
                return;
            } else {
                orig_SceneUpdateC(a);
            }
        }
    }
    auto orig_SceneUpdateB = (void (*)(void *a)) nullptr;
    void SceneUpdateB(void *a) {
        if (replace_projection_matrix == true) {
            if (renderLeft == true) {
                orig_SceneUpdateB(a);
            } else {
                orig_SceneUpdateB(a);
            }
        } else {
            orig_SceneUpdateB(a);
        }
    }
    auto orig_SceneUpdate = (void (*)(void *a)) nullptr;
    void SceneUpdate(void *a) {
        if (replace_projection_matrix == true) {
            if (renderLeft == true) {
                RE::BSGraphics::Renderer::GetSingleton()->Lock();
                {
                    // Preserve the engine barrier, but never spin forever on a failed query.
                    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
                    auto* context = renderer->GetRendererDataSingleton()->context;
                    REX::W32::D3D11_QUERY_DESC desc{};
                    desc.query = REX::W32::D3D11_QUERY::D3D11_QUERY_EVENT;
                    REX::W32::ID3D11Query* query = nullptr;
                    if (renderer->GetDevice()->CreateQuery(&desc, &query) == 0 && query) {
                        context->End(query);
                        context->Flush();
                        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
                        while (std::chrono::steady_clock::now() < deadline && context->GetData(query, nullptr, 0, 0) == 1) {
                            std::this_thread::sleep_for(std::chrono::microseconds(100));
                        }
                        query->Release();
                    }
                }
                if (in_draw_call.load() == 1) {
                    auto version = REL::Module::get().version();
                    if (version == REL::Version(1, 6, 1170, 0)) {
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x48\x83\xc4\x48\xc3\x90\x90", 7,
                                        "\x80\x3d\xd3\x69\x1e\x01\x00", 7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x80\x3d\xd3\x69\x1e\x01\x00", 7,
                                        "\x48\x83\xc4\x48\xc3\x90\x90", 7);
                    } else if (version == REL::Version(1, 7, 104, 0)) {
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x48\x83\xc4\x48\xc3\x90\x90", 7,
                                        "\x80\x3d\x7b\x62\x0c\x01\x00", 7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x80\x3d\x7b\x62\x0c\x01\x00", 7,
                                        "\x48\x83\xc4\x48\xc3\x90\x90", 7);
                    } else if (version == REL::Version(1, 5, 97, 0)) {
                        REL::safe_write(REL::RelocationID(75461, 0).address() + 0xe, "\x48\x83\xc4\x28\xc3\x90\x90", 7,
                                        "\x80\x3d\x63\xce\x09\x01\x00", 7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(75461, 0).address() + 0xe, "\x80\x3d\x63\xce\x09\x01\x00", 7,
                                        "\x48\x83\xc4\x28\xc3\x90\x90", 7);
                    }
                    if (!nativephone::capture(RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain, renderLeft, pairHead))
                    RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain->Present(
                        nativephone::independentTiming() ? 0 : RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().presentInterval, 0);
                } else {
                    // The game presents this eye, so take it just before. The result only concerns our own Present.
                    if (in_second_eye.load())
                        nativephone::capture(RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain, renderLeft, pairHead);
                    orig_SceneUpdate(a);
                }
                {
                    // Preserve the engine barrier, but never spin forever on a failed query.
                    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
                    auto* context = renderer->GetRendererDataSingleton()->context;
                    REX::W32::D3D11_QUERY_DESC desc{};
                    desc.query = REX::W32::D3D11_QUERY::D3D11_QUERY_EVENT;
                    REX::W32::ID3D11Query* query = nullptr;
                    if (renderer->GetDevice()->CreateQuery(&desc, &query) == 0 && query) {
                        context->End(query);
                        context->Flush();
                        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
                        while (std::chrono::steady_clock::now() < deadline && context->GetData(query, nullptr, 0, 0) == 1) {
                            std::this_thread::sleep_for(std::chrono::microseconds(100));
                        }
                        query->Release();
                    }
                }
                RE::BSGraphics::Renderer::GetSingleton()->Unlock();

                return;
            } else {
                RE::BSGraphics::Renderer::GetSingleton()->Lock();
                {
                    // Preserve the engine barrier, but never spin forever on a failed query.
                    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
                    auto* context = renderer->GetRendererDataSingleton()->context;
                    REX::W32::D3D11_QUERY_DESC desc{};
                    desc.query = REX::W32::D3D11_QUERY::D3D11_QUERY_EVENT;
                    REX::W32::ID3D11Query* query = nullptr;
                    if (renderer->GetDevice()->CreateQuery(&desc, &query) == 0 && query) {
                        context->End(query);
                        context->Flush();
                        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
                        while (std::chrono::steady_clock::now() < deadline && context->GetData(query, nullptr, 0, 0) == 1) {
                            std::this_thread::sleep_for(std::chrono::microseconds(100));
                        }
                        query->Release();
                    }
                }
                if (in_draw_call.load() == 1) {
                    auto version = REL::Module::get().version();
                    if (version == REL::Version(1, 6, 1170, 0)) {
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x48\x83\xc4\x48\xc3\x90\x90", 7,
                                        "\x80\x3d\xd3\x69\x1e\x01\x00",7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x80\x3d\xd3\x69\x1e\x01\x00", 7,
                                        "\x48\x83\xc4\x48\xc3\x90\x90",7);
                    }
                    else if (version == REL::Version(1, 7, 104, 0)) {
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x48\x83\xc4\x48\xc3\x90\x90", 7,
                                        "\x80\x3d\x7b\x62\x0c\x01\x00", 7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(0, 77246).address() + 0xe, "\x80\x3d\x7b\x62\x0c\x01\x00", 7,
                                        "\x48\x83\xc4\x48\xc3\x90\x90", 7);
                    } else if (version == REL::Version(1, 5, 97, 0)) {
                        REL::safe_write(REL::RelocationID(75461, 0).address() + 0xe, "\x48\x83\xc4\x28\xc3\x90\x90", 7,
                                        "\x80\x3d\x63\xce\x09\x01\x00", 7);
                        orig_SceneUpdate(a);
                        REL::safe_write(REL::RelocationID(75461, 0).address() + 0xe, "\x80\x3d\x63\xce\x09\x01\x00", 7,
                                        "\x48\x83\xc4\x28\xc3\x90\x90", 7);
                    }
                    if (!nativephone::capture(RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain, renderLeft, pairHead))
                    RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain->Present(
                        nativephone::independentTiming() ? 0 : RE::BSGraphics::Renderer::GetSingleton()->GetRuntimeData().presentInterval, 0);
                } else {
                    // The game presents this eye, so take it just before. The result only concerns our own Present.
                    if (in_second_eye.load())
                        nativephone::capture(RE::BSGraphics::Renderer::GetSingleton()->GetCurrentRenderWindow()->swapChain, renderLeft, pairHead);
                    orig_SceneUpdate(a);
                }         
                
                {
                    // Preserve the engine barrier, but never spin forever on a failed query.
                    auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
                    auto* context = renderer->GetRendererDataSingleton()->context;
                    REX::W32::D3D11_QUERY_DESC desc{};
                    desc.query = REX::W32::D3D11_QUERY::D3D11_QUERY_EVENT;
                    REX::W32::ID3D11Query* query = nullptr;
                    if (renderer->GetDevice()->CreateQuery(&desc, &query) == 0 && query) {
                        context->End(query);
                        context->Flush();
                        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
                        while (std::chrono::steady_clock::now() < deadline && context->GetData(query, nullptr, 0, 0) == 1) {
                            std::this_thread::sleep_for(std::chrono::microseconds(100));
                        }
                        query->Release();
                    }
                }
                RE::BSGraphics::Renderer::GetSingleton()->Unlock();

                return;
            }
        } else {
            orig_SceneUpdate(a);
        }
    }
    static bool DoFrameCounterBugFix = false;
    auto FrameCounterBug = (void (*)(RE::NiAVObject **)) nullptr;

    void FrameCounterBugFix(RE::NiAVObject **obj) {
        if (obj[2]->GetRTTI()->IsKindOf((RE::NiRTTI *) RE::NiRTTI_BSDynamicTriShape.address())) {
            RE::BSDynamicTriShape *shape = (RE::BSDynamicTriShape *) obj[2];
            if (shape) {
                if (DoFrameCounterBugFix) {
                    if (!shape->GetGeometryRuntimeData().rendererData) {
                        logger::info("rendererData was missing");
                        return;
                    }
                }
            }
        }
        FrameCounterBug(obj);
    }
    auto orig_UnequipObject =
        (void (*)(RE::Actor *a_actor, RE::TESBoundObject *a_object, RE::ExtraDataList *a_extraData, uint32_t a_count, const RE::BGSEquipSlot *a_slot,
                  bool a_queueEquip, bool a_forceEquip, bool a_playSounds, bool a_applyNow, const RE::BGSEquipSlot *a_slotToReplace)) nullptr;
    uint8_t original_scenegraph_call[5];  
    bool original_scenegraph_call_ready = false;
    auto orig_DrawCallHook = (void (*)(void *t, float)) nullptr;
    void DrawCallHook(void *t, float mode) {
        if (replace_projection_matrix == true) {
            if (auto renderer = RE::BSGraphics::Renderer::GetSingleton()) {
                static thread_local phonevr::FramePacer pacer;
                if (nativephone::independentTiming()) {
                    std::this_thread::sleep_until(pacer.next(phonevr::FramePacer::Clock::now()));
                    // Present interval is selected per call; never mutate engine settings.
                } else { pacer.reset(); }
                float *WorldTimeFrame = (float *) REL::RelocationID(523660, 410199).address();
                float *RealTimeFrame = (float *) REL::RelocationID(523661, 410200).address();
                if (initial_frame == 0xFFFFFFFF) {
                    initial_frame = (*(uint32_t *) REL::RelocationID(525008, 411489).address());
                }
                
                RE::BSGraphics::Renderer::GetSingleton()->Lock();
                {
                    std::scoped_lock l(garbage_mutex);
                    DoFrameCounterBugFix = true;
                }
                RefreshEyeProfile();
                pairHead=nativephone::headPose();
                pairPosition=nativephone::headPosition();
                renderLeft = (initial_frame & 1) == 0;
                in_draw_call.store(1);
                /* uint64_t SceneGraphCall =
                    (uint64_t) REL::RelocationID(35556, 36555).address() + (uint64_t) REL::VariantOffset(0x585, 0x5f0, 0x0).offset();
                if (original_scenegraph_call_ready == false) {
                    memcpy(original_scenegraph_call, (void *) SceneGraphCall, 5);
                    original_scenegraph_call_ready = true;
                }*/
                //REL::safe_write(SceneGraphCall,"\x90\x90\x90\x90\x90",5);
                orig_DrawCallHook(t, mode);
                renderLeft = !renderLeft;
                in_draw_call.store(0);
                //REL::safe_write(SceneGraphCall, original_scenegraph_call, 5);
                in_second_eye.store(true);
                orig_DrawCallHook(t, mode);
                in_second_eye.store(false);
                
                {
                    std::scoped_lock l(garbage_mutex);
                    DoFrameCounterBugFix = false;
                }
                RE::BSGraphics::Renderer::GetSingleton()->Unlock();
                
            }
        } else {
            orig_DrawCallHook(t, mode);
        }
    }
    auto orig_PlayerCameraUpdate = (void (*)(RE::PlayerCamera *)) nullptr;
    auto orig_SetJobTaskEvent = (void (*)(uint32_t id)) nullptr;
    void SetJobTaskEventHook(uint32_t id) {
        if (id == 0x6 && in_draw_call.load() == 1) {
            return;
        }
        if (id == 0x7 && in_draw_call.load() == 1) {
            return;
        }
        if (id == 0x8 && in_draw_call.load()==1) {
            return;
            //orig_SetJobTaskEvent(id);
        }
        if (id == 0x9 && in_draw_call.load() == 1) {
            return;
        }
        orig_SetJobTaskEvent(id);
    }
    auto orig_garbage = (void (*)(void *g, uint64_t p2, uint64_t p3, uint64_t p4)) nullptr;
    void Garbage(void* g, uint64_t p2, uint64_t p3, uint64_t p4) {
        {
            std::scoped_lock l(garbage_mutex);
            if (DoFrameCounterBugFix) {
                ((void (*)(uint32_t task_event)) REL::RelocationID(0, 69514).address())(0x10);
                return;
            }
            orig_garbage(g, p2, p3, p4);
            return;
        }
    }
    void GameEventHandler::onLoad() {
        logger::info("onLoad()");
        Hooks::install();
        if (patched == false) {
            auto version = REL::Module::get().version();
            if (version == REL::Version(1, 7, 104, 0)) {
                orig_garbage = (void (*)(void *g, uint64_t p2, uint64_t p3, uint64_t p4)) REL::RelocationID(0, 39077).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_garbage,Garbage);
                DetourTransactionCommit();
                FrameCounterBug = (void (*)(RE::NiAVObject **)) REL::RelocationID(100847, 107637).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) FrameCounterBug, FrameCounterBugFix);
                DetourTransactionCommit();
                orig_SetFrameBufferMatricesHook = (void (*)(void *t, uint64_t arg2)) REL::RelocationID(0, 77258).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetFrameBufferMatricesHook, SetFrameBufferMatricesHook);
                DetourTransactionCommit();
                orig_SetJobTaskEvent = (void (*)(uint32_t id)) REL::RelocationID(0, 69514).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetJobTaskEvent, SetJobTaskEventHook);
                DetourTransactionCommit();
                auto &trampoline = SKSE::GetTrampoline();
                SKSE::AllocTrampoline(14);
                orig_DrawCallHook =
                    (void (*)(void *t, float delta)) trampoline.write_call<5>(REL::RelocationID(0, 36564).address() + 0xaa9, DrawCallHook);
                SKSE::AllocTrampoline(14);
                orig_SceneUpdate = (void (*)(void *a)) (REL::RelocationID(0, 77246).address());
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SceneUpdate, SceneUpdate);
                DetourTransactionCommit();
                SKSE::AllocTrampoline(14);
                orig_SceneUpdateB =
                    (void (*)(void *a)) trampoline.write_call<5>(REL::RelocationID(0, 36555).address() + 0x5f0, SceneUpdateB);

                patched = true;
            } else if (version == REL::Version(1, 6, 1170, 0)) {
                orig_garbage = (void (*)(void *g, uint64_t p2, uint64_t p3, uint64_t p4)) REL::RelocationID(0, 39077).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_garbage, Garbage);
                DetourTransactionCommit();
                FrameCounterBug = (void (*)(RE::NiAVObject **)) REL::RelocationID(100847, 107637).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) FrameCounterBug, FrameCounterBugFix);
                DetourTransactionCommit();
                orig_SetFrameBufferMatricesHook = (void (*)(void *t, uint64_t arg2)) REL::RelocationID(0, 77258).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetFrameBufferMatricesHook, SetFrameBufferMatricesHook);
                DetourTransactionCommit();
                auto &trampoline = SKSE::GetTrampoline();
                orig_SetJobTaskEvent = (void (*)(uint32_t id)) REL::RelocationID(0, 69514).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetJobTaskEvent, SetJobTaskEventHook);
                DetourTransactionCommit();
                SKSE::AllocTrampoline(14);
                orig_DrawCallHook =
                    (void (*)(void *t, float delta)) trampoline.write_call<5>(REL::RelocationID(0, 36564).address() + 0xa97, DrawCallHook);
                SKSE::AllocTrampoline(14);
                orig_SceneUpdate = (void (*)(void *a))(REL::RelocationID(0, 77246).address());
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SceneUpdate, SceneUpdate);
                DetourTransactionCommit();
                orig_SceneUpdateB =
                    (void (*)(void *a)) trampoline.write_call<5>(REL::RelocationID(0, 36555).address() + 0x5f0, SceneUpdateB);

                patched = true;
            } else if (version == REL::Version(1, 5, 97, 0)) {
                FrameCounterBug = (void (*)(RE::NiAVObject **)) REL::RelocationID(100847, 107637).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) FrameCounterBug, FrameCounterBugFix);
                DetourTransactionCommit();
                orig_SetFrameBufferMatricesHook = (void (*)(void *t, uint64_t arg2)) REL::RelocationID(75472, 0).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetFrameBufferMatricesHook, SetFrameBufferMatricesHook);
                DetourTransactionCommit();
                orig_SetJobTaskEvent = (void (*)(uint32_t id)) REL::RelocationID(68165,0).address();
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SetJobTaskEvent, SetJobTaskEventHook);
                DetourTransactionCommit();
                auto &trampoline = SKSE::GetTrampoline();
                SKSE::AllocTrampoline(14);
                orig_DrawCallHook =
                    (void (*)(void *t, float delta)) trampoline.write_call<5>(REL::RelocationID(35565, 0).address() + 0x5d2, DrawCallHook);
                SKSE::AllocTrampoline(14);
                orig_SceneUpdate = (void (*)(void *a))(REL::RelocationID(75461,0).address());
                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(&(PVOID &) orig_SceneUpdate, SceneUpdate);
                DetourTransactionCommit();
                //orig_SceneUpdate = (void (*)(void *a)) trampoline.write_call<5>(REL::RelocationID(35556, 0).address() + 0x596, SceneUpdate);
                SKSE::AllocTrampoline(14);
                orig_SceneUpdateB =
                    (void (*)(void *a)) trampoline.write_call<5>(REL::RelocationID(35556, 0).address() + 0x585, SceneUpdateB);

                patched = true;
            }
            if (patched) firstperson::install();
        }
    }

    void GameEventHandler::onPostLoad() {
        logger::info("onPostLoad()");
    }
    bool SetSeparation(RE::StaticFunctionTag *, float value) {
        if (!eyeprofile::valid(value, 0, 100)) return false;
        eyeSeparation.store(value);
        return true;
    }
    bool SetConverge(RE::StaticFunctionTag *, float value) {
        if (!eyeprofile::valid(value, -0.25f, 0.25f)) return false;
        converge.store(value);
        return true;
    }
    void GameEventHandler::onPostPostLoad() {
        logger::info("onPostPostLoad()");
    }

    void GameEventHandler::onInputLoaded() {
        logger::info("onInputLoaded()");
    }
    void SkySetupGeometry(RE::BSShader *s, RE::BSRenderPass *pass, uint32_t flags) {
        skyOnly = true;
        SetFrameBufferMatricesHook(nullptr, 0);
        skyOnly = false;
        orig_SkySetupGeometry(s, pass, flags);
    }
    void SkyRestoreGeometry(RE::BSShader *s, RE::BSRenderPass *pass, uint32_t flags) {
        SetFrameBufferMatricesHook(nullptr, 0);
        orig_SkyRestoreGeometry(s, pass, flags);
    }
    void GameEventHandler::onDataLoaded() {
        if (!patched) {
            logger::warn("Unsupported runtime: skipping AEVRSSE data hooks");
            return;
        }
        
        orig_SkySetupGeometry = (void (*)(RE::BSShader *s, RE::BSRenderPass *pass, uint32_t flags)) *
                                (uintptr_t *) (RE::VTABLE_BSSkyShader[0].address() + (0x6 * 8));
        orig_SkyRestoreGeometry = (void (*)(RE::BSShader *s, RE::BSRenderPass *pass, uint32_t flags)) *
                                  (uintptr_t *) (RE::VTABLE_BSSkyShader[0].address() + (0x7 * 8));
        REL::Relocation(RE::VTABLE_BSSkyShader[0]).write_vfunc(6, SkySetupGeometry);
        REL::Relocation(RE::VTABLE_BSSkyShader[0]).write_vfunc(7, SkyRestoreGeometry);
        RE::SkyrimVM::GetSingleton()->GetImpl()->RegisterFunction("SetSeparation", "AEVRSSE", SetSeparation, false);
        RE::SkyrimVM::GetSingleton()->GetImpl()->RegisterFunction("SetConverge", "AEVRSSE", SetConverge, false);
        auto light_array = RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESObjectLIGH>();
        for (auto *light: light_array) {
            light->data.flags.reset(RE::TES_LIGHT_FLAGS::kHemiShadow);
            light->data.flags.reset(RE::TES_LIGHT_FLAGS::kOmniShadow);
            light->data.flags.reset(RE::TES_LIGHT_FLAGS::kSpotShadow);
        }
        worldsignals::install();
        nativephone::start();
        // Otherwise the game stops drawing as soon as another window, such as the controller page, has focus.
        if (nativephone::running())
            if (auto* ini = RE::INISettingCollection::GetSingleton())
                if (auto* setting = ini->GetSetting("bAlwaysActive:General")) setting->data.b = true;
        firstperson::onDataLoaded();
        logger::info("onDataLoaded()");
    }

    void GameEventHandler::onNewGame() {
        firstperson::onGameLoaded();
        logger::info("onNewGame()");
    }

    void GameEventHandler::onPreLoadGame() {
        logger::info("onPreLoadGame()");
    }

    void GameEventHandler::onPostLoadGame() {
        firstperson::onGameLoaded();
        logger::info("onPostLoadGame()");
    }

    void GameEventHandler::onSaveGame() {
        logger::info("onSaveGame()");
    }

    void GameEventHandler::onDeleteGame() {
        logger::info("onDeleteGame()");
    }
}  // namespace plugin
