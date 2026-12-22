#pragma once
// =====================================================================================================================
//  Editor.h  -  Editeur de scene base sur Dear ImGui (fichier unique, header-only)
//
//  Contenu :
//    - Initialisation / shutdown d'ImGui (backends GLFW + Vulkan, docking)
//    - Hierarchy  : arbre des entites base sur HierarchyComponent, drag & drop pour re-parenter,
//                   menu contextuel (creer enfant, dupliquer, detacher, supprimer), filtre par nom
//    - Inspector  : nom, Transform (position / rotation en degres / scale), Camera, Mesh, Material,
//                   Hierarchy (lecture seule), "Add Component" et suppression de components
//    - Creation   : entite vide, camera, modele (.obj + texture) depuis le menu ou la hierarchie
//    - Gizmos     : translation (axes + plans), rotation (cercles), scale (axes + uniforme),
//                   espace World / Local, snapping (Ctrl ou option), selection par clic dans la vue
//
//  Raccourcis (hors saisie de texte) :
//    W / E / R : translation / rotation / scale      Q : bascule World / Local
//    Suppr     : supprimer la selection               Ctrl+D : dupliquer      Ctrl (maintenu) : snapping
//
//  Utilisation (voir Application.h) :
//    editor.Init(window, renderer);        // apres renderer.Init + scene.Load
//    editor.Update(scene);                 // chaque frame, apres scene.Update, avant renderer.Draw
//    editor.Shutdown();                    // apres renderer.WaitIdle, avant scene.Unload / renderer.Destroy
//
//  Conventions de math du moteur : Mat4 row-major, vecteurs colonnes (p' = M * p), translation en data[3/7/11].
//  La projection stockee dans renderList n'a PAS le flip Y Vulkan (applique dans Renderer::Draw).
//
//  Parenting : le champ HierarchyComponent::parent fait foi. Un parent egal a l'entite elle-meme, mort ou
//  invalide signifie "pas de parent". Les gizmos se basent sur modelMatrix (ce qui est reellement rendu) et
//  convertissent les deplacements dans l'espace du parent : ils restent corrects que la propagation des
//  matrices parent -> enfant soit active ou non.
// =====================================================================================================================

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"

#include "Core/Scene.h"
#include "Core/Window/Window.h"
#include "Core/ECS/World.h"
#include "Core/ECS/Components/CameraComponent.h"
#include "Core/ECS/Components/HierarchyComponent.h"
#include "Core/ECS/Components/MaterialComponent.h"
#include "Core/ECS/Components/MeshComponent.h"
#include "Core/ECS/Components/TransformComponent.h"
#include "LowRenderer/Renderer.h"
#include "Resources/ResourcesManager.h"
#include "RHI/VulkanCommandList.h"
#include "RHI/VulkanDevice.h"
#include "RHI/VulkanInstance.h"
#include "RHI/VulkanRenderPass.h"
#include "RHI/VulkanSwapChain.h"

// Nom affiche dans l'editeur (component optionnel, ajoute a la premiere edition du nom)
struct NameComponent
{
    std::string name;
};

// =====================================================================================================================
//  Petites fonctions de math utilisees par l'editeur
// =====================================================================================================================
namespace EditorMath
{
    inline Vector3D Vec(float x, float y, float z) { return Vector3D(x, y, z); }
    inline float    Dot(const Vector3D& a, const Vector3D& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline Vector3D Cross(const Vector3D& a, const Vector3D& b)
    {
        return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
    }
    inline float    Length(const Vector3D& v) { return std::sqrt(Dot(v, v)); }
    inline Vector3D Normalize(const Vector3D& v, const Vector3D& fallback = Vector3D(1.f, 0.f, 0.f))
    {
        float len = Length(v);
        return len > 1e-6f ? Vec(v.x / len, v.y / len, v.z / len) : fallback;
    }
    inline Vector3D Add(const Vector3D& a, const Vector3D& b) { return Vec(a.x + b.x, a.y + b.y, a.z + b.z); }
    inline Vector3D Sub(const Vector3D& a, const Vector3D& b) { return Vec(a.x - b.x, a.y - b.y, a.z - b.z); }
    inline Vector3D Mul(const Vector3D& a, float s) { return Vec(a.x * s, a.y * s, a.z * s); }
    inline Vector3D Axis(int i) { return Vec(i == 0 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, i == 2 ? 1.f : 0.f); }
    inline float    Get(const Vector3D& v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }
    inline void     Set(Vector3D& v, int i, float value) { (i == 0 ? v.x : (i == 1 ? v.y : v.z)) = value; }

    inline Vector3D Column(const Mat4& m, int c) { return Vec(m.data[c], m.data[4 + c], m.data[8 + c]); }
    inline Vector3D Translation(const Mat4& m) { return Column(m, 3); }

    inline Vector3D TransformPoint(const Mat4& m, const Vector3D& p)
    {
        const float* d = m.data;
        return Vec(d[0] * p.x + d[1] * p.y + d[2]  * p.z + d[3],
                   d[4] * p.x + d[5] * p.y + d[6]  * p.z + d[7],
                   d[8] * p.x + d[9] * p.y + d[10] * p.z + d[11]);
    }

    inline Vector3D TransformDirection(const Mat4& m, const Vector3D& v)
    {
        const float* d = m.data;
        return Vec(d[0] * v.x + d[1] * v.y + d[2]  * v.z,
                   d[4] * v.x + d[5] * v.y + d[6]  * v.z,
                   d[8] * v.x + d[9] * v.y + d[10] * v.z);
    }

    // Inverse generale 4x4 (cofacteurs). Retourne l'identite si la matrice est singuliere.
    inline Mat4 Inverse(const Mat4& mat)
    {
        const float* m = mat.data;
        float inv[16];

        inv[0]  =  m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
        inv[4]  = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
        inv[8]  =  m[4] * m[9]  * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
        inv[12] = -m[4] * m[9]  * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
        inv[1]  = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
        inv[5]  =  m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
        inv[9]  = -m[0] * m[9]  * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
        inv[13] =  m[0] * m[9]  * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
        inv[2]  =  m[1] * m[6]  * m[15] - m[1] * m[7]  * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7]  - m[13] * m[3] * m[6];
        inv[6]  = -m[0] * m[6]  * m[15] + m[0] * m[7]  * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7]  + m[12] * m[3] * m[6];
        inv[10] =  m[0] * m[5]  * m[15] - m[0] * m[7]  * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7]  - m[12] * m[3] * m[5];
        inv[14] = -m[0] * m[5]  * m[14] + m[0] * m[6]  * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6]  + m[12] * m[2] * m[5];
        inv[3]  = -m[1] * m[6]  * m[11] + m[1] * m[7]  * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9]  * m[2] * m[7]  + m[9]  * m[3] * m[6];
        inv[7]  =  m[0] * m[6]  * m[11] - m[0] * m[7]  * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8]  * m[2] * m[7]  - m[8]  * m[3] * m[6];
        inv[11] = -m[0] * m[5]  * m[11] + m[0] * m[7]  * m[9]  + m[4] * m[1] * m[11] - m[4] * m[3] * m[9]  - m[8]  * m[1] * m[7]  + m[8]  * m[3] * m[5];
        inv[15] =  m[0] * m[5]  * m[10] - m[0] * m[6]  * m[9]  - m[4] * m[1] * m[10] + m[4] * m[2] * m[9]  + m[8]  * m[1] * m[6]  - m[8]  * m[2] * m[5];

        float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
        Mat4 result = Mat4::Identity();
        if (std::fabs(det) < 1e-12f)
            return result;

        float invDet = 1.f / det;
        for (int i = 0; i < 16; i++)
            result.data[i] = inv[i] * invDet;
        return result;
    }

    // Meme calcul que TransformSystem : T * R * S
    inline Mat4 LocalMatrix(const TransformComponent& t)
    {
        return Mat4::SetTranslation(t.position) * Mat4::FromQuaternion(t.rotation) * Mat4::SetScale(t.scale);
    }

    // Parametre t du point de la droite (c, d) le plus proche du rayon (o, r). d et r normalises.
    inline float ClosestParamOnLine(const Vector3D& o, const Vector3D& r, const Vector3D& c, const Vector3D& d)
    {
        Vector3D w0 = Sub(o, c);
        float b = Dot(r, d);
        float dd = Dot(r, w0);
        float e = Dot(d, w0);
        float denom = 1.f - b * b;
        if (denom < 1e-6f)
            return e;
        return (e - b * dd) / denom;
    }

    inline bool RayPlane(const Vector3D& o, const Vector3D& r, const Vector3D& p, const Vector3D& n, Vector3D& hit)
    {
        float denom = Dot(n, r);
        if (std::fabs(denom) < 1e-5f)
            return false;
        float t = Dot(n, Sub(p, o)) / denom;
        if (t < 0.f)
            return false;
        hit = Add(o, Mul(r, t));
        return true;
    }

    inline bool QuatNearlyEqual(const Quaternion& a, const Quaternion& b)
    {
        return std::fabs(a.x - b.x) < 1e-5f && std::fabs(a.y - b.y) < 1e-5f &&
               std::fabs(a.z - b.z) < 1e-5f && std::fabs(a.w - b.w) < 1e-5f;
    }

    inline float Snap(float value, float step) { return step > 0.f ? std::round(value / step) * step : value; }

    // --- 2D (ecran) ---
    inline float DistToSegment(ImVec2 p, ImVec2 a, ImVec2 b)
    {
        ImVec2 ab(b.x - a.x, b.y - a.y), ap(p.x - a.x, p.y - a.y);
        float len2 = ab.x * ab.x + ab.y * ab.y;
        float t = len2 > 1e-6f ? std::clamp((ap.x * ab.x + ap.y * ab.y) / len2, 0.f, 1.f) : 0.f;
        float dx = a.x + ab.x * t - p.x, dy = a.y + ab.y * t - p.y;
        return std::sqrt(dx * dx + dy * dy);
    }

    inline bool PointInQuad(ImVec2 p, const ImVec2 q[4])
    {
        int sign = 0;
        for (int i = 0; i < 4; i++)
        {
            ImVec2 a = q[i], b = q[(i + 1) % 4];
            float cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
            int s = cross > 0.f ? 1 : (cross < 0.f ? -1 : 0);
            if (s == 0) continue;
            if (sign == 0) sign = s;
            else if (s != sign) return false;
        }
        return true;
    }
}

// =====================================================================================================================
//  Editor
// =====================================================================================================================
class Editor
{
public:
    // -----------------------------------------------------------------------------------------------------------------
    //  Cycle de vie
    // -----------------------------------------------------------------------------------------------------------------
    void Init(Window& window, Renderer& inRenderer)
    {
        renderer = &inRenderer;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
        io.IniFilename = "editor_layout.ini";

        ApplyStyle();

        ImGui_ImplGlfw_InitForVulkan(window.GetHandle(), true);

        auto* vkInstance   = static_cast<VulkanInstance*>(renderer->GetInstance());
        auto* vkDevice     = static_cast<VulkanDevice*>(renderer->GetDevice());
        auto* vkRenderPass = static_cast<VulkanRenderPass*>(renderer->GetRenderPass());
        auto* vkSwapChain  = static_cast<VulkanSwapChain*>(renderer->GetSwapChain());

        uint32_t imageCount = static_cast<uint32_t>(vkSwapChain->GetImages().size());
        imageCount = std::max<uint32_t>(imageCount, std::max<uint32_t>(2u, MAX_FRAMES_IN_FLIGHT));

        ImGui_ImplVulkan_InitInfo info{};
        info.ApiVersion         = VK_API_VERSION_1_0;
        info.Instance           = vkInstance->GetVkInstance();
        info.PhysicalDevice     = vkDevice->GetPhysicalDevice();
        info.Device             = vkDevice->GetDevice();
        info.QueueFamily        = vkDevice->FindQueueFamilies(vkDevice->GetPhysicalDevice()).graphicsFamily.value();
        info.Queue              = vkDevice->GetGraphicsQueue();
        info.DescriptorPoolSize = 64; // pool interne cree par le backend
        info.MinImageCount      = 2;
        info.ImageCount         = imageCount;
        info.PipelineInfoMain.RenderPass  = vkRenderPass->Get();
        info.PipelineInfoMain.Subpass     = 0;
        info.PipelineInfoMain.MSAASamples = vkRenderPass->GetAttachments().empty()
                                              ? VK_SAMPLE_COUNT_1_BIT
                                              : vkRenderPass->GetAttachments()[0].samples;
        info.CheckVkResultFn = [](VkResult result)
        {
            if (result != VK_SUCCESS)
                fprintf(stderr, "[Editor] Vulkan error: %d\n", static_cast<int>(result));
        };
        ImGui_ImplVulkan_Init(&info);

        renderer->SetUIRenderCallback([](ICommandList* commandList)
        {
            ImDrawData* drawData = ImGui::GetDrawData();
            if (drawData && drawData->Valid)
                ImGui_ImplVulkan_RenderDrawData(drawData, static_cast<VulkanCommandList*>(commandList)->GetCommandBuffer());
        });

        initialized = true;
    }

    void Shutdown()
    {
        if (!initialized)
            return;

        renderer->SetUIRenderCallback(nullptr);
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        // Les ressources doivent etre relachees avant la destruction du ResourcesManager
        meshLibrary.clear();
        materialLibrary.clear();
        eulerCache.clear();
        world = nullptr;
        initialized = false;
    }

    // Chaque frame : apres scene.Update(), avant renderer.Draw()
    void Update(Scene& scene)
    {
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        world = scene.world;
        if (world)
        {
            RefreshCache();
            CollectResources();
            if (hasSelection && !IsValid(selected))
                hasSelection = false;

            HandleShortcuts();
            DrawMainMenuBar();
            DrawDockSpace();
            if (showHierarchy) DrawHierarchyPanel();
            if (showInspector) DrawInspectorPanel();
            if (showStats)     DrawStatsPanel();
            DrawCreateModelPopup();
            DrawViewportToolbar();

            BuildView(scene);
            DrawSceneOverlay();

            FlushDeferred();
        }

        if (showDemo)
            ImGui::ShowDemoWindow(&showDemo);

        ImGui::Render();
    }

private:
    enum class GizmoOp    { Translate, Rotate, Scale };
    enum class GizmoSpace { World, Local };

    struct NamedMesh     { std::string name; std::shared_ptr<IMesh> mesh; };
    struct NamedMaterial { std::string name; std::shared_ptr<IMaterial> material; };
    struct EulerEntry    { uint32_t generation = UINT32_MAX; Quaternion rotation{ 0.f, 0.f, 0.f, 1.f }; Vector3D degrees{ 0.f, 0.f, 0.f }; };

    // Infos de camera reconstruites depuis renderList (view / projection)
    struct ViewInfo
    {
        bool     valid = false;
        Mat4     view, proj, viewProj;
        Vector3D position{ 0.f, 0.f, 0.f };
        Vector3D right{ 1.f, 0.f, 0.f };
        Vector3D up{ 0.f, 1.f, 0.f };
        Vector3D forward{ 0.f, 0.f, -1.f };
        ImVec2   origin{ 0.f, 0.f };
        ImVec2   size{ 1.f, 1.f };
    };

    // Etat d'un drag de gizmo
    struct DragState
    {
        int        handle = -1;          // translate: 0-2 axes, 3-5 plans | rotate: 0-2 | scale: 0-2 axes, 3 uniforme
        GizmoOp    op = GizmoOp::Translate;
        GizmoSpace space = GizmoSpace::World;
        Entity     entity{};
        Vector3D   startPosition{ 0.f, 0.f, 0.f };
        Quaternion startRotation{ 0.f, 0.f, 0.f, 1.f };
        Vector3D   startScale{ 1.f, 1.f, 1.f };
        Mat4       invParent;            // monde -> espace du parent
        Vector3D   center{ 0.f, 0.f, 0.f };
        Vector3D   axes[3];
        Vector3D   planeStart{ 0.f, 0.f, 0.f };
        float      t0 = 0.f;
        Vector3D   rotPrev{ 1.f, 0.f, 0.f };
        Vector3D   rotStart{ 1.f, 0.f, 0.f };
        float      angle = 0.f;
        float      visualScale[3] = { 1.f, 1.f, 1.f };
        ImVec2     mouseStart{ 0.f, 0.f };
    };

    // -----------------------------------------------------------------------------------------------------------------
    //  Style
    // -----------------------------------------------------------------------------------------------------------------
    void ApplyStyle()
    {
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding    = 4.f;
        style.FrameRounding     = 3.f;
        style.GrabRounding      = 3.f;
        style.TabRounding       = 3.f;
        style.PopupRounding     = 3.f;
        style.ScrollbarRounding = 6.f;
        style.WindowBorderSize  = 1.f;
        style.FramePadding      = ImVec2(6.f, 4.f);
        style.ItemSpacing       = ImVec2(6.f, 5.f);
        style.IndentSpacing     = 14.f;

        ImVec4* c = style.Colors;
        c[ImGuiCol_WindowBg]           = ImVec4(0.11f, 0.11f, 0.12f, 1.00f);
        c[ImGuiCol_ChildBg]            = ImVec4(0.11f, 0.11f, 0.12f, 1.00f);
        c[ImGuiCol_PopupBg]            = ImVec4(0.13f, 0.13f, 0.14f, 0.98f);
        c[ImGuiCol_Header]             = ImVec4(0.22f, 0.24f, 0.28f, 1.00f);
        c[ImGuiCol_HeaderHovered]      = ImVec4(0.28f, 0.31f, 0.37f, 1.00f);
        c[ImGuiCol_HeaderActive]       = ImVec4(0.26f, 0.42f, 0.66f, 1.00f);
        c[ImGuiCol_FrameBg]            = ImVec4(0.17f, 0.17f, 0.19f, 1.00f);
        c[ImGuiCol_FrameBgHovered]     = ImVec4(0.22f, 0.22f, 0.25f, 1.00f);
        c[ImGuiCol_FrameBgActive]      = ImVec4(0.26f, 0.26f, 0.30f, 1.00f);
        c[ImGuiCol_TitleBg]            = ImVec4(0.09f, 0.09f, 0.10f, 1.00f);
        c[ImGuiCol_TitleBgActive]      = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
        c[ImGuiCol_Tab]                = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
        c[ImGuiCol_TabHovered]         = ImVec4(0.28f, 0.31f, 0.37f, 1.00f);
        c[ImGuiCol_TabSelected]        = ImVec4(0.20f, 0.22f, 0.26f, 1.00f);
        c[ImGuiCol_Button]             = ImVec4(0.20f, 0.21f, 0.24f, 1.00f);
        c[ImGuiCol_ButtonHovered]      = ImVec4(0.28f, 0.31f, 0.37f, 1.00f);
        c[ImGuiCol_ButtonActive]       = ImVec4(0.26f, 0.42f, 0.66f, 1.00f);
        c[ImGuiCol_DockingEmptyBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Cache des entites / hierarchie (reconstruit chaque frame et apres chaque modification structurelle)
    // -----------------------------------------------------------------------------------------------------------------
    void RefreshCache()
    {
        aliveGenerations.clear();
        childrenOf.clear();
        roots.clear();

        std::vector<Entity> entities = world->GetEntities();
        for (const Entity& e : entities)
            aliveGenerations[e.index] = e.generation;

        for (const Entity& e : entities)
        {
            Entity parent;
            if (GetParent(e, parent))
                childrenOf[parent.index].push_back(e);
            else
                roots.push_back(e);
        }
    }

    bool IsValid(Entity e) const
    {
        auto it = aliveGenerations.find(e.index);
        return it != aliveGenerations.end() && it->second == e.generation;
    }

    bool GetParent(Entity e, Entity& outParent)
    {
        if (!world->Has<HierarchyComponent>(e))
            return false;
        Entity parent = world->Get<HierarchyComponent>(e).parent;
        if (parent == e || !IsValid(parent))
            return false;
        outParent = parent;
        return true;
    }

    const std::vector<Entity>& GetChildren(Entity e) const
    {
        static const std::vector<Entity> empty;
        auto it = childrenOf.find(e.index);
        return it != childrenOf.end() ? it->second : empty;
    }

    // Vrai si 'ancestor' est un ancetre (strict) de 'e'
    bool IsAncestor(Entity ancestor, Entity e)
    {
        Entity current = e, parent;
        for (int guard = 0; guard < 4096 && GetParent(current, parent); guard++)
        {
            if (parent == ancestor)
                return true;
            current = parent;
        }
        return false;
    }

    std::string GetName(Entity e)
    {
        if (world->Has<NameComponent>(e) && !world->Get<NameComponent>(e).name.empty())
            return world->Get<NameComponent>(e).name;
        if (world->Has<CameraComponent>(e)) return "Camera " + std::to_string(e.index);
        if (world->Has<MeshComponent>(e))   return "Mesh " + std::to_string(e.index);
        return "Entity " + std::to_string(e.index);
    }

    void Select(Entity e)
    {
        selected = e;
        hasSelection = true;
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Operations sur la scene
    // -----------------------------------------------------------------------------------------------------------------
    void Defer(std::function<void()> fn) { deferred.push_back(std::move(fn)); }

    void FlushDeferred()
    {
        // Les operations peuvent en ajouter d'autres : on boucle par index
        for (size_t i = 0; i < deferred.size(); i++)
        {
            auto fn = std::move(deferred[i]);
            fn();
            RefreshCache();
        }
        deferred.clear();
        if (hasSelection && !IsValid(selected))
            hasSelection = false;
    }

    // Re-parente 'child' sous 'newParent' (ou le detache si hasNewParent == false).
    // Le transform local est conserve.
    void SetParent(Entity child, Entity newParent, bool hasNewParent)
    {
        if (hasNewParent && (newParent == child || IsAncestor(child, newParent)))
            return; // empeche les cycles

        Entity oldParent;
        if (GetParent(child, oldParent) && world->Has<HierarchyComponent>(oldParent))
        {
            auto& siblings = world->Get<HierarchyComponent>(oldParent).children;
            siblings.erase(std::remove(siblings.begin(), siblings.end(), child), siblings.end());
        }

        // On s'assure que les components existent AVANT de prendre des references (Add peut reallouer)
        if (!world->Has<HierarchyComponent>(child))
            world->Add<HierarchyComponent>(child, HierarchyComponent{ child, {} });
        if (hasNewParent && !world->Has<HierarchyComponent>(newParent))
            world->Add<HierarchyComponent>(newParent, HierarchyComponent{ newParent, {} });

        if (hasNewParent)
        {
            auto& children = world->Get<HierarchyComponent>(newParent).children;
            if (std::find(children.begin(), children.end(), child) == children.end())
                children.push_back(child);
            world->Get<HierarchyComponent>(child).parent = newParent;
        }
        else
        {
            world->Get<HierarchyComponent>(child).parent = child; // parent == soi-meme => racine
        }
        RefreshCache();
    }

    Entity CreateEntity(const std::string& name, Entity parent, bool hasParent)
    {
        Entity e = world->Create();
        world->Add<TransformComponent>(e, TransformComponent{});
        world->Add<NameComponent>(e, NameComponent{ name });
        RefreshCache();
        if (hasParent && IsValid(parent))
            SetParent(e, parent, true);
        Select(e);
        return e;
    }

    void CreateCamera(Entity parent, bool hasParent)
    {
        Entity e = CreateEntity("Camera", parent, hasParent);
        world->Add<CameraComponent>(e, CameraComponent{});
    }

    void CreateModel(const std::string& meshPath, const std::string& texturePath, Entity parent, bool hasParent)
    {
        std::shared_ptr<IMesh> mesh = LoadMesh(meshPath);
        if (!mesh)
            return;
        std::shared_ptr<IMaterial> material = LoadMaterial(texturePath);
        if (!material)
            return;

        Entity e = CreateEntity(std::filesystem::path(meshPath).stem().string(), parent, hasParent);
        world->Add<MeshComponent>(e, MeshComponent{ mesh });
        world->Add<MaterialComponent>(e, MaterialComponent{ material });
    }

    void DestroyRecursive(Entity e)
    {
        if (!IsValid(e))
            return;

        // Recupere tout le sous-arbre avant de modifier quoi que ce soit
        std::vector<Entity> subtree;
        std::vector<Entity> stack{ e };
        while (!stack.empty())
        {
            Entity current = stack.back();
            stack.pop_back();
            subtree.push_back(current);
            for (const Entity& child : GetChildren(current))
                stack.push_back(child);
        }

        SetParent(e, e, false); // detache du parent (nettoie la liste children)

        for (const Entity& entity : subtree)
        {
            eulerCache.erase(entity.index);
            if (hasSelection && selected == entity)
                hasSelection = false;
            world->Destroy(entity);
        }
        RefreshCache();
    }

    Entity DuplicateRecursive(Entity source, Entity parent, bool hasParent)
    {
        std::vector<Entity> sourceChildren = GetChildren(source); // copie : le cache va changer

        Entity copy = world->Create();
        if (world->Has<TransformComponent>(source)) world->Add<TransformComponent>(copy, world->Get<TransformComponent>(source));
        if (world->Has<CameraComponent>(source))    world->Add<CameraComponent>(copy, world->Get<CameraComponent>(source));
        if (world->Has<MeshComponent>(source))      world->Add<MeshComponent>(copy, world->Get<MeshComponent>(source));
        if (world->Has<MaterialComponent>(source))  world->Add<MaterialComponent>(copy, world->Get<MaterialComponent>(source));
        world->Add<NameComponent>(copy, NameComponent{ GetName(source) });
        RefreshCache();

        if (hasParent)
            SetParent(copy, parent, true);

        for (const Entity& child : sourceChildren)
            DuplicateRecursive(child, copy, true);

        return copy;
    }

    void DuplicateSelection()
    {
        if (!hasSelection)
            return;
        Entity source = selected;
        Defer([this, source]
        {
            if (!IsValid(source))
                return;
            Entity parent;
            bool hasParent = GetParent(source, parent);
            Entity copy = DuplicateRecursive(source, parent, hasParent);
            if (world->Has<NameComponent>(copy))
                world->Get<NameComponent>(copy).name += " (copy)";
            Select(copy);
        });
    }

    void DeleteSelection()
    {
        if (!hasSelection)
            return;
        Entity target = selected;
        Defer([this, target] { DestroyRecursive(target); });
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Ressources (meshes / materials connus de l'editeur)
    // -----------------------------------------------------------------------------------------------------------------
    void CollectResources()
    {
        world->Each<MeshComponent>([&](Entity, MeshComponent& component)
        {
            if (!component.mesh) return;
            bool known = std::any_of(meshLibrary.begin(), meshLibrary.end(),
                                     [&](const NamedMesh& m) { return m.mesh == component.mesh; });
            if (!known)
                meshLibrary.push_back({ "Mesh #" + std::to_string(meshLibrary.size()), component.mesh });
        });

        world->Each<MaterialComponent>([&](Entity, MaterialComponent& component)
        {
            if (!component.material) return;
            bool known = std::any_of(materialLibrary.begin(), materialLibrary.end(),
                                     [&](const NamedMaterial& m) { return m.material == component.material; });
            if (!known)
            {
                std::string name = component.material->materialName.empty()
                                     ? "Material #" + std::to_string(materialLibrary.size())
                                     : component.material->materialName;
                materialLibrary.push_back({ name, component.material });
            }
        });
    }

    std::shared_ptr<IMesh> LoadMesh(const std::string& path)
    {
        if (!std::filesystem::exists(path))
        {
            lastError = "Fichier introuvable : " + path;
            return nullptr;
        }
        try
        {
            std::shared_ptr<IMesh> mesh = renderer->GetResourcesManager()->Load<IMesh>(path.c_str());
            if (!mesh)
            {
                lastError = "Echec du chargement : " + path;
                return nullptr;
            }
            bool known = std::any_of(meshLibrary.begin(), meshLibrary.end(),
                                     [&](const NamedMesh& m) { return m.mesh == mesh; });
            if (!known)
                meshLibrary.push_back({ std::filesystem::path(path).filename().string(), mesh });
            lastError.clear();
            return mesh;
        }
        catch (const std::exception& ex)
        {
            lastError = ex.what();
        }
        return nullptr;
    }

    std::shared_ptr<IMaterial> LoadMaterial(const std::string& texturePath)
    {
        if (!std::filesystem::exists(texturePath))
        {
            lastError = "Fichier introuvable : " + texturePath;
            return nullptr;
        }
        try
        {
            ResourcesManager* resources = renderer->GetResourcesManager();
            std::shared_ptr<ITexture> texture = resources->Load<ITexture>(texturePath.c_str());

            std::string name = "Material_" + std::filesystem::path(texturePath).stem().string();
            MaterialDesc desc{ texture, nullptr, renderer->GetSampler(), renderer->GetPipeline(), renderer->GetUniformBuffers() };
            std::shared_ptr<IMaterial> material = resources->Load<IMaterial, MaterialDesc>(name.c_str(), std::move(desc));
            if (!material)
            {
                lastError = "Echec de creation du material : " + texturePath;
                return nullptr;
            }
            bool known = std::any_of(materialLibrary.begin(), materialLibrary.end(),
                                     [&](const NamedMaterial& m) { return m.material == material; });
            if (!known)
                materialLibrary.push_back({ name, material });
            lastError.clear();
            return material;
        }
        catch (const std::exception& ex)
        {
            lastError = ex.what();
        }
        return nullptr;
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Raccourcis
    // -----------------------------------------------------------------------------------------------------------------
    void HandleShortcuts()
    {
        ImGuiIO& io = ImGui::GetIO();
        if (io.WantTextInput || drag.handle >= 0)
            return;

        if (ImGui::IsKeyPressed(ImGuiKey_W, false) && !io.KeyCtrl) gizmoOp = GizmoOp::Translate;
        if (ImGui::IsKeyPressed(ImGuiKey_E, false) && !io.KeyCtrl) gizmoOp = GizmoOp::Rotate;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false) && !io.KeyCtrl) gizmoOp = GizmoOp::Scale;
        if (ImGui::IsKeyPressed(ImGuiKey_Q, false) && !io.KeyCtrl)
            gizmoSpace = gizmoSpace == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World;
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
            DeleteSelection();
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false))
            DuplicateSelection();
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Menu principal + dockspace
    // -----------------------------------------------------------------------------------------------------------------
    void DrawCreateMenuItems(Entity parent, bool hasParent)
    {
        if (ImGui::MenuItem("Empty"))
            Defer([=, this] { CreateEntity("Entity", parent, hasParent); });
        if (ImGui::MenuItem("Camera"))
            Defer([=, this] { CreateCamera(parent, hasParent); });
        if (ImGui::MenuItem("Model..."))
        {
            createModelParent    = parent;
            createModelHasParent = hasParent;
            requestCreateModelPopup = true;
        }
    }

    void DrawMainMenuBar()
    {
        if (!ImGui::BeginMainMenuBar())
            return;

        if (ImGui::BeginMenu("Create"))
        {
            DrawCreateMenuItems(Entity{}, false);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit"))
        {
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, hasSelection)) DuplicateSelection();
            if (ImGui::MenuItem("Delete", "Suppr", false, hasSelection))     DeleteSelection();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Gizmo"))
        {
            if (ImGui::MenuItem("Translate", "W", gizmoOp == GizmoOp::Translate)) gizmoOp = GizmoOp::Translate;
            if (ImGui::MenuItem("Rotate",    "E", gizmoOp == GizmoOp::Rotate))    gizmoOp = GizmoOp::Rotate;
            if (ImGui::MenuItem("Scale",     "R", gizmoOp == GizmoOp::Scale))     gizmoOp = GizmoOp::Scale;
            ImGui::Separator();
            if (ImGui::MenuItem("Local space", "Q", gizmoSpace == GizmoSpace::Local))
                gizmoSpace = gizmoSpace == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World;
            ImGui::MenuItem("Snapping", "Ctrl", &snapEnabled);
            ImGui::SetNextItemWidth(120.f);
            ImGui::DragFloat("Translate snap", &snapTranslate, 0.05f, 0.01f, 100.f, "%.2f");
            ImGui::SetNextItemWidth(120.f);
            ImGui::DragFloat("Rotate snap", &snapRotateDeg, 1.f, 1.f, 180.f, "%.0f deg");
            ImGui::SetNextItemWidth(120.f);
            ImGui::DragFloat("Scale snap", &snapScale, 0.01f, 0.01f, 10.f, "%.2f");
            ImGui::SetNextItemWidth(120.f);
            ImGui::DragFloat("Gizmo size", &gizmoSizePx, 1.f, 40.f, 300.f, "%.0f px");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window"))
        {
            ImGui::MenuItem("Hierarchy", nullptr, &showHierarchy);
            ImGui::MenuItem("Inspector", nullptr, &showInspector);
            ImGui::MenuItem("Stats",     nullptr, &showStats);
            ImGui::MenuItem("Entity markers", nullptr, &showMarkers);
            ImGui::Separator();
            ImGui::MenuItem("ImGui Demo", nullptr, &showDemo);
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();

        if (requestCreateModelPopup)
        {
            ImGui::OpenPopup("Create Model");
            requestCreateModelPopup = false;
        }
    }

    void DrawDockSpace()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        dockspaceId = ImGui::GetID("EditorDockSpace");

        // Layout par defaut (si aucun editor_layout.ini)
        if (ImGui::DockBuilderGetNode(dockspaceId) == nullptr)
        {
            ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_PassthruCentralNode);
            ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->WorkSize);
            ImGuiID center = dockspaceId;
            ImGuiID left   = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left,  0.22f, nullptr, &center);
            ImGuiID right  = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30f, nullptr, &center);
            ImGuiID bottomLeft = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.25f, nullptr, &left);
            ImGui::DockBuilderDockWindow("Hierarchy", left);
            ImGui::DockBuilderDockWindow("Stats", bottomLeft);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderFinish(dockspaceId);
        }

        ImGui::DockSpaceOverViewport(dockspaceId, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

        // Zone de la vue 3D = noeud central du dockspace
        viewportMin = viewport->WorkPos;
        viewportMax = ImVec2(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y);
        if (ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dockspaceId))
        {
            viewportMin = central->Pos;
            viewportMax = ImVec2(central->Pos.x + central->Size.x, central->Pos.y + central->Size.y);
        }
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Hierarchy
    // -----------------------------------------------------------------------------------------------------------------
    void DrawHierarchyPanel()
    {
        if (!ImGui::Begin("Hierarchy", &showHierarchy))
        {
            ImGui::End();
            return;
        }

        if (ImGui::Button("+ Create"))
            ImGui::OpenPopup("HierarchyCreate");
        if (ImGui::BeginPopup("HierarchyCreate"))
        {
            DrawCreateMenuItems(Entity{}, false);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##filter", "Filtrer...", hierarchyFilter, sizeof(hierarchyFilter));
        ImGui::Separator();

        ImGui::BeginChild("HierarchyTree");

        if (hierarchyFilter[0] != '\0')
        {
            // Mode filtre : liste a plat
            std::string filter = ToLower(hierarchyFilter);
            for (const Entity& e : world->GetEntities())
            {
                std::string name = GetName(e);
                if (ToLower(name).find(filter) == std::string::npos)
                    continue;
                ImGui::PushID(static_cast<int>(e.index));
                if (ImGui::Selectable(name.c_str(), hasSelection && selected == e))
                    Select(e);
                ImGui::PopID();
            }
        }
        else
        {
            std::vector<Entity> sortedRoots = roots;
            std::sort(sortedRoots.begin(), sortedRoots.end(), [](const Entity& a, const Entity& b) { return a.index < b.index; });
            for (const Entity& e : sortedRoots)
                DrawEntityNode(e);
        }

        // Zone vide restante : drop pour detacher, clic pour deselectionner, clic droit pour creer
        ImVec2 avail = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("##HierarchyEmpty", ImVec2(std::max(avail.x, 1.f), std::max(avail.y, 40.f)));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            hasSelection = false;
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("EDITOR_ENTITY"))
            {
                Entity dropped = *static_cast<const Entity*>(payload->Data);
                Defer([=, this] { if (IsValid(dropped)) SetParent(dropped, dropped, false); });
            }
            ImGui::EndDragDropTarget();
        }
        if (ImGui::BeginPopupContextItem("HierarchyEmptyContext"))
        {
            DrawCreateMenuItems(Entity{}, false);
            ImGui::EndPopup();
        }

        ImGui::EndChild();
        ImGui::End();
    }

    void DrawEntityNode(Entity e)
    {
        std::vector<Entity> children = GetChildren(e);
        std::sort(children.begin(), children.end(), [](const Entity& a, const Entity& b) { return a.index < b.index; });

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                                   ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
        if (children.empty())
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        if (hasSelection && selected == e)
            flags |= ImGuiTreeNodeFlags_Selected;

        // Ouvre automatiquement les parents de la selection (ex : selection depuis la vue 3D)
        if (!children.empty() && hasSelection && selectionChangedFromViewport && IsAncestor(e, selected))
            ImGui::SetNextItemOpen(true);

        std::string name = GetName(e);
        bool isCamera = world->Has<CameraComponent>(e);
        bool hasMesh  = world->Has<MeshComponent>(e);
        const char* tag = isCamera ? "[C]" : (hasMesh ? "[M]" : "[ ]");

        if (isCamera) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.80f, 1.00f, 1.f));
        bool open = ImGui::TreeNodeEx(reinterpret_cast<void*>(static_cast<intptr_t>(e.index) + 1), flags, "%s %s", tag, name.c_str());
        if (isCamera) ImGui::PopStyleColor();

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
            Select(e);

        // Drag source
        if (ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload("EDITOR_ENTITY", &e, sizeof(Entity));
            ImGui::Text("%s", name.c_str());
            ImGui::EndDragDropSource();
        }

        // Drop target : devient enfant de e
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("EDITOR_ENTITY"))
            {
                Entity dropped = *static_cast<const Entity*>(payload->Data);
                if (!(dropped == e) && !IsAncestor(dropped, e))
                    Defer([=, this] { if (IsValid(dropped) && IsValid(e)) SetParent(dropped, e, true); });
            }
            ImGui::EndDragDropTarget();
        }

        // Menu contextuel
        ImGui::PushID(static_cast<int>(e.index));
        if (ImGui::BeginPopupContextItem("EntityContext"))
        {
            Select(e);
            if (ImGui::BeginMenu("Create child"))
            {
                DrawCreateMenuItems(e, true);
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Duplicate", "Ctrl+D")) DuplicateSelection();
            Entity parent;
            if (ImGui::MenuItem("Unparent", nullptr, false, GetParent(e, parent)))
                Defer([=, this] { if (IsValid(e)) SetParent(e, e, false); });
            ImGui::Separator();
            if (ImGui::MenuItem("Delete", "Suppr")) DeleteSelection();
            ImGui::EndPopup();
        }
        ImGui::PopID();

        if (open && !children.empty())
        {
            for (const Entity& child : children)
                DrawEntityNode(child);
            ImGui::TreePop();
        }
    }

    static std::string ToLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Inspector
    // -----------------------------------------------------------------------------------------------------------------
    void DrawInspectorPanel()
    {
        if (!ImGui::Begin("Inspector", &showInspector))
        {
            ImGui::End();
            return;
        }

        if (!hasSelection)
        {
            ImGui::TextDisabled("Aucune entite selectionnee.");
            ImGui::End();
            return;
        }

        Entity e = selected;
        ImGui::PushID(static_cast<int>(e.index));

        // --- Nom ---
        char nameBuffer[128];
        std::string name = GetName(e);
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", name.c_str());
        ImGui::SetNextItemWidth(-90.f);
        if (ImGui::InputText("##Name", nameBuffer, sizeof(nameBuffer)))
        {
            if (!world->Has<NameComponent>(e))
                world->Add<NameComponent>(e, NameComponent{});
            world->Get<NameComponent>(e).name = nameBuffer;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("id %u.%u", e.index, e.generation);

        ImGui::Separator();

        // --- Components ---
        if (world->Has<TransformComponent>(e))  DrawTransformInspector(e);
        if (world->Has<CameraComponent>(e))     DrawCameraInspector(e);
        if (world->Has<MeshComponent>(e))       DrawMeshInspector(e);
        if (world->Has<MaterialComponent>(e))   DrawMaterialInspector(e);
        if (world->Has<HierarchyComponent>(e))  DrawHierarchyInspector(e);

        if (world->Has<MeshComponent>(e) != world->Has<MaterialComponent>(e) || !world->Has<TransformComponent>(e))
        {
            if (world->Has<MeshComponent>(e) || world->Has<MaterialComponent>(e))
                ImGui::TextColored(ImVec4(1.f, 0.75f, 0.3f, 1.f), "Rendu : Mesh + Material + Transform requis.");
        }

        if (!lastError.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.f, 0.4f, 0.4f, 1.f), "%s", lastError.c_str());
        }

        // --- Add component ---
        ImGui::Spacing();
        ImGui::Separator();
        float buttonWidth = 200.f;
        ImGui::SetCursorPosX(std::max(0.f, (ImGui::GetContentRegionAvail().x - buttonWidth) * 0.5f));
        if (ImGui::Button("Add Component", ImVec2(buttonWidth, 0.f)))
            ImGui::OpenPopup("AddComponent");
        if (ImGui::BeginPopup("AddComponent"))
        {
            if (ImGui::MenuItem("Transform", nullptr, false, !world->Has<TransformComponent>(e)))
                Defer([=, this] { if (IsValid(e) && !world->Has<TransformComponent>(e)) world->Add<TransformComponent>(e, TransformComponent{}); });
            if (ImGui::MenuItem("Camera", nullptr, false, !world->Has<CameraComponent>(e)))
                Defer([=, this] { if (IsValid(e) && !world->Has<CameraComponent>(e)) world->Add<CameraComponent>(e, CameraComponent{}); });
            if (ImGui::MenuItem("Mesh", nullptr, false, !world->Has<MeshComponent>(e)))
                Defer([=, this]
                {
                    if (!IsValid(e) || world->Has<MeshComponent>(e)) return;
                    world->Add<MeshComponent>(e, MeshComponent{ meshLibrary.empty() ? nullptr : meshLibrary.front().mesh });
                });
            if (ImGui::MenuItem("Material", nullptr, false, !world->Has<MaterialComponent>(e)))
                Defer([=, this]
                {
                    if (!IsValid(e) || world->Has<MaterialComponent>(e)) return;
                    world->Add<MaterialComponent>(e, MaterialComponent{ materialLibrary.empty() ? nullptr : materialLibrary.front().material });
                });
            ImGui::EndPopup();
        }

        ImGui::PopID();
        ImGui::End();
    }

    // En-tete de component avec bouton de suppression. Retourne false si replie.
    template<typename T>
    bool ComponentHeader(const char* label, Entity e, bool removable = true)
    {
        bool keep = true;
        bool open = ImGui::CollapsingHeader(label, removable ? &keep : nullptr, ImGuiTreeNodeFlags_DefaultOpen);
        if (!keep)
            Defer([=, this] { if (IsValid(e) && world->Has<T>(e)) world->Remove<T>(e); });
        return open && keep;
    }

    // Ligne "label | X Y Z" avec boutons colores de reset par axe
    bool DrawVec3Control(const char* label, Vector3D& value, float resetValue, float speed = 0.05f)
    {
        bool changed = false;
        ImGui::PushID(label);

        if (ImGui::BeginTable("##vec3", 2, ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, 70.f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableSetColumnIndex(1);

            static const ImVec4 colors[3] = {
                ImVec4(0.75f, 0.22f, 0.22f, 1.f), ImVec4(0.30f, 0.62f, 0.22f, 1.f), ImVec4(0.22f, 0.38f, 0.78f, 1.f) };
            static const char* axisNames[3] = { "X", "Y", "Z" };

            float lineHeight = ImGui::GetFrameHeight();
            float fullWidth = ImGui::GetContentRegionAvail().x;
            float itemWidth = std::max(20.f, (fullWidth - 3.f * lineHeight - 2.f * ImGui::GetStyle().ItemSpacing.x) / 3.f);

            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, ImGui::GetStyle().ItemSpacing.y));
            for (int i = 0; i < 3; i++)
            {
                if (i > 0) ImGui::SameLine(0.f, ImGui::GetStyle().FramePadding.x);
                ImGui::PushStyleColor(ImGuiCol_Button, colors[i]);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(colors[i].x + 0.1f, colors[i].y + 0.1f, colors[i].z + 0.1f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, colors[i]);
                if (ImGui::Button(axisNames[i], ImVec2(lineHeight, lineHeight)))
                {
                    EditorMath::Set(value, i, resetValue);
                    changed = true;
                }
                ImGui::PopStyleColor(3);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(itemWidth);
                float v = EditorMath::Get(value, i);
                ImGui::PushID(i);
                if (ImGui::DragFloat("##v", &v, speed, 0.f, 0.f, "%.3f"))
                {
                    EditorMath::Set(value, i, v);
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
            ImGui::EndTable();
        }

        ImGui::PopID();
        return changed;
    }

    void DrawTransformInspector(Entity e)
    {
        if (!ComponentHeader<TransformComponent>("Transform", e))
            return;

        TransformComponent& t = world->Get<TransformComponent>(e);

        DrawVec3Control("Position", t.position, 0.f);

        // Rotation affichee en angles d'Euler (degres), avec cache pour eviter les sauts pendant l'edition
        EulerEntry& cache = eulerCache[e.index];
        if (cache.generation != e.generation || !EditorMath::QuatNearlyEqual(cache.rotation, t.rotation))
        {
            Vector3D rad = t.rotation.ToEulerAngles();
            cache.generation = e.generation;
            cache.rotation = t.rotation;
            cache.degrees = EditorMath::Vec(RadToDeg(rad.x), RadToDeg(rad.y), RadToDeg(rad.z));
        }
        if (DrawVec3Control("Rotation", cache.degrees, 0.f, 0.5f))
        {
            t.rotation = Quaternion::FromEuler(EditorMath::Vec(DegToRad(cache.degrees.x), DegToRad(cache.degrees.y), DegToRad(cache.degrees.z)));
            t.rotation.Normalize();
            cache.rotation = t.rotation;
        }

        DrawVec3Control("Scale", t.scale, 1.f);

        if (ImGui::SmallButton("Reset transform"))
        {
            t.position = EditorMath::Vec(0.f, 0.f, 0.f);
            t.rotation = Quaternion(0.f, 0.f, 0.f, 1.f);
            t.scale    = EditorMath::Vec(1.f, 1.f, 1.f);
        }
        ImGui::Spacing();
    }

    void DrawCameraInspector(Entity e)
    {
        if (!ComponentHeader<CameraComponent>("Camera", e))
            return;

        CameraComponent& camera = world->Get<CameraComponent>(e);
        float fovDeg = RadToDeg(camera.fovY);
        if (ImGui::SliderFloat("FOV Y", &fovDeg, 10.f, 150.f, "%.1f deg"))
            camera.fovY = DegToRad(fovDeg);
        ImGui::DragFloat("Near", &camera.nearPlane, 0.01f, 0.001f, camera.farPlane - 0.001f, "%.3f");
        ImGui::DragFloat("Far",  &camera.farPlane,  0.5f, camera.nearPlane + 0.001f, 100000.f, "%.1f");

        int cameraCount = 0;
        world->Each<CameraComponent>([&](Entity, CameraComponent&) { cameraCount++; });
        if (cameraCount > 1)
            ImGui::TextColored(ImVec4(1.f, 0.75f, 0.3f, 1.f), "%d cameras : RenderSystem utilise la derniere.", cameraCount);
        ImGui::Spacing();
    }

    void DrawMeshInspector(Entity e)
    {
        if (!ComponentHeader<MeshComponent>("Mesh", e))
            return;

        MeshComponent& component = world->Get<MeshComponent>(e);

        std::string current = "None";
        for (const NamedMesh& m : meshLibrary)
            if (m.mesh == component.mesh) current = m.name;

        if (ImGui::BeginCombo("Mesh", current.c_str()))
        {
            if (ImGui::Selectable("None", component.mesh == nullptr))
                component.mesh = nullptr;
            for (size_t i = 0; i < meshLibrary.size(); i++)
            {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(meshLibrary[i].name.c_str(), meshLibrary[i].mesh == component.mesh))
                    component.mesh = meshLibrary[i].mesh;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }

        ImGui::InputText("Path##mesh", meshPathBuffer, sizeof(meshPathBuffer));
        if (ImGui::Button("Load mesh"))
        {
            std::string path = meshPathBuffer;
            Defer([=, this]
            {
                std::shared_ptr<IMesh> mesh = LoadMesh(path);
                if (mesh && IsValid(e) && world->Has<MeshComponent>(e))
                    world->Get<MeshComponent>(e).mesh = mesh;
            });
        }
        ImGui::Spacing();
    }

    void DrawMaterialInspector(Entity e)
    {
        if (!ComponentHeader<MaterialComponent>("Material", e))
            return;

        MaterialComponent& component = world->Get<MaterialComponent>(e);

        std::string current = "None";
        for (const NamedMaterial& m : materialLibrary)
            if (m.material == component.material) current = m.name;

        if (ImGui::BeginCombo("Material", current.c_str()))
        {
            if (ImGui::Selectable("None", component.material == nullptr))
                component.material = nullptr;
            for (size_t i = 0; i < materialLibrary.size(); i++)
            {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(materialLibrary[i].name.c_str(), materialLibrary[i].material == component.material))
                    component.material = materialLibrary[i].material;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }

        ImGui::InputText("Texture##mat", texturePathBuffer, sizeof(texturePathBuffer));
        if (ImGui::Button("Create material from texture"))
        {
            std::string path = texturePathBuffer;
            Defer([=, this]
            {
                std::shared_ptr<IMaterial> material = LoadMaterial(path);
                if (material && IsValid(e) && world->Has<MaterialComponent>(e))
                    world->Get<MaterialComponent>(e).material = material;
            });
        }
        ImGui::Spacing();
    }

    void DrawHierarchyInspector(Entity e)
    {
        if (!ImGui::CollapsingHeader("Hierarchy"))
            return;

        Entity parent;
        if (GetParent(e, parent))
        {
            ImGui::Text("Parent : %s", GetName(parent).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Select##parent"))
                Select(parent);
            ImGui::SameLine();
            if (ImGui::SmallButton("Unparent"))
                Defer([=, this] { if (IsValid(e)) SetParent(e, e, false); });
        }
        else
        {
            ImGui::TextDisabled("Parent : aucun (racine)");
        }

        const std::vector<Entity>& children = GetChildren(e);
        ImGui::Text("Enfants : %d", static_cast<int>(children.size()));
        for (const Entity& child : children)
        {
            ImGui::PushID(static_cast<int>(child.index));
            ImGui::BulletText("%s", GetName(child).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Select"))
                Select(child);
            ImGui::PopID();
        }
        ImGui::TextDisabled("Glisser-deposer dans la Hierarchy pour re-parenter.");
        ImGui::Spacing();
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Fenetres annexes
    // -----------------------------------------------------------------------------------------------------------------
    void DrawCreateModelPopup()
    {
        ImGui::SetNextWindowSize(ImVec2(460.f, 0.f), ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal("Create Model", nullptr, ImGuiWindowFlags_NoSavedSettings))
            return;

        ImGui::InputText("Mesh (.obj)", meshPathBuffer, sizeof(meshPathBuffer));
        ImGui::InputText("Texture", texturePathBuffer, sizeof(texturePathBuffer));
        if (createModelHasParent && IsValid(createModelParent))
            ImGui::TextDisabled("Parent : %s", GetName(createModelParent).c_str());
        if (!lastError.empty())
            ImGui::TextColored(ImVec4(1.f, 0.4f, 0.4f, 1.f), "%s", lastError.c_str());

        if (ImGui::Button("Create", ImVec2(120.f, 0.f)))
        {
            std::string meshPath = meshPathBuffer, texturePath = texturePathBuffer;
            Entity parent = createModelParent;
            bool hasParent = createModelHasParent;
            Defer([=, this] { CreateModel(meshPath, texturePath, parent, hasParent); });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.f, 0.f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void DrawStatsPanel()
    {
        if (!ImGui::Begin("Stats", &showStats))
        {
            ImGui::End();
            return;
        }
        ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("%.1f FPS (%.2f ms)", io.Framerate, 1000.f / std::max(io.Framerate, 0.001f));
        ImGui::Text("Entites : %d", static_cast<int>(aliveGenerations.size()));
        ImGui::Text("Meshes : %d  |  Materials : %d", static_cast<int>(meshLibrary.size()), static_cast<int>(materialLibrary.size()));
        ImGui::End();
    }

    void DrawViewportToolbar()
    {
        ImGui::SetNextWindowPos(ImVec2(viewportMin.x + 8.f, viewportMin.y + 8.f));
        ImGui::SetNextWindowBgAlpha(0.65f);
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking |
                                 ImGuiWindowFlags_NoMove;
        if (ImGui::Begin("##ViewportToolbar", nullptr, flags))
        {
            auto toolButton = [&](const char* label, bool active) -> bool
            {
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
                bool pressed = ImGui::Button(label);
                if (active) ImGui::PopStyleColor();
                return pressed;
            };

            if (toolButton("Move (W)", gizmoOp == GizmoOp::Translate)) gizmoOp = GizmoOp::Translate;
            ImGui::SameLine();
            if (toolButton("Rotate (E)", gizmoOp == GizmoOp::Rotate))  gizmoOp = GizmoOp::Rotate;
            ImGui::SameLine();
            if (toolButton("Scale (R)", gizmoOp == GizmoOp::Scale))    gizmoOp = GizmoOp::Scale;
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            if (ImGui::Button(gizmoSpace == GizmoSpace::World ? "World (Q)" : "Local (Q)"))
                gizmoSpace = gizmoSpace == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World;
            ImGui::SameLine();
            ImGui::Checkbox("Snap", &snapEnabled);
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Vue 3D : projection, rayons
    // -----------------------------------------------------------------------------------------------------------------
    void BuildView(Scene& scene)
    {
        view = ViewInfo{};
        const Mat4& V = scene.renderList.view;
        const Mat4& P = scene.renderList.projection;

        // Projection perspective attendue : derniere ligne (0, 0, -1, 0)
        if (P.data[14] > -0.5f || std::fabs(P.data[0]) < 1e-6f || std::fabs(P.data[5]) < 1e-6f)
            return;

        const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
        view.view     = V;
        view.proj     = P;
        view.viewProj = P * V;
        view.origin   = mainViewport->Pos;
        view.size     = mainViewport->Size;
        if (view.size.x < 1.f || view.size.y < 1.f)
            return;

        // Lignes de la vue = axes camera (right, up, back)
        view.right   = EditorMath::Vec(V.data[0], V.data[1], V.data[2]);
        view.up      = EditorMath::Vec(V.data[4], V.data[5], V.data[6]);
        Vector3D back = EditorMath::Vec(V.data[8], V.data[9], V.data[10]);
        view.forward = EditorMath::Mul(back, -1.f);
        // eye = -R^T * t
        view.position = EditorMath::Mul(EditorMath::Add(EditorMath::Add(EditorMath::Mul(view.right, V.data[3]),
                                                                        EditorMath::Mul(view.up, V.data[7])),
                                                        EditorMath::Mul(back, V.data[11])), -1.f);
        view.valid = true;
    }

    bool WorldToScreen(const Vector3D& p, ImVec2& out) const
    {
        const float* m = view.viewProj.data;
        float x = m[0]  * p.x + m[1]  * p.y + m[2]  * p.z + m[3];
        float y = m[4]  * p.x + m[5]  * p.y + m[6]  * p.z + m[7];
        float w = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
        if (w < 1e-4f)
            return false;
        x /= w;
        y /= w;
        // projection sans flip Vulkan : y NDC vers le haut
        out = ImVec2(view.origin.x + (x * 0.5f + 0.5f) * view.size.x,
                     view.origin.y + (1.f - (y * 0.5f + 0.5f)) * view.size.y);
        return true;
    }

    void ScreenRay(ImVec2 mouse, Vector3D& origin, Vector3D& direction) const
    {
        float nx = ((mouse.x - view.origin.x) / view.size.x) * 2.f - 1.f;
        float ny = 1.f - ((mouse.y - view.origin.y) / view.size.y) * 2.f;
        Vector3D dir = EditorMath::Add(view.forward,
                       EditorMath::Add(EditorMath::Mul(view.right, nx / view.proj.data[0]),
                                       EditorMath::Mul(view.up,    ny / view.proj.data[5])));
        origin = view.position;
        direction = EditorMath::Normalize(dir, view.forward);
    }

    // Longueur monde pour que le gizmo fasse ~gizmoSizePx pixels a l'ecran
    float GizmoWorldLength(const Vector3D& center) const
    {
        float depth = EditorMath::Dot(EditorMath::Sub(center, view.position), view.forward);
        depth = std::max(depth, 0.01f);
        float pixelsPerUnit = 0.5f * view.size.y * view.proj.data[5] / depth;
        return gizmoSizePx / std::max(pixelsPerUnit, 1e-4f);
    }

    bool MouseInViewport() const
    {
        ImVec2 m = ImGui::GetIO().MousePos;
        return m.x >= viewportMin.x && m.y >= viewportMin.y && m.x <= viewportMax.x && m.y <= viewportMax.y;
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Overlay de la vue 3D : marqueurs, selection par clic, gizmos
    // -----------------------------------------------------------------------------------------------------------------
    void DrawSceneOverlay()
    {
        selectionChangedFromViewport = false;
        if (!view.valid)
        {
            drag.handle = -1;
            return;
        }

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        ImGuiIO& io = ImGui::GetIO();

        bool gizmoHovered = false;
        if (hasSelection && world->Has<TransformComponent>(selected))
            gizmoHovered = UpdateAndDrawGizmo(drawList);
        else
            drag.handle = -1;

        if (showMarkers)
            DrawEntityMarkers(drawList);

        // Selection par clic : entite dont l'origine est la plus proche du curseur
        bool canClick = !io.WantCaptureMouse && MouseInViewport() && !gizmoHovered && drag.handle < 0;
        if (canClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            float bestDist = 14.f;
            bool found = false;
            Entity best{};
            world->Each<TransformComponent>([&](Entity e, TransformComponent& t)
            {
                if (world->Has<CameraComponent>(e)) return;
                ImVec2 s;
                if (!WorldToScreen(EditorMath::Translation(t.modelMatrix), s)) return;
                float dx = s.x - io.MousePos.x, dy = s.y - io.MousePos.y;
                float dist = std::sqrt(dx * dx + dy * dy);
                if (dist < bestDist) { bestDist = dist; best = e; found = true; }
            });
            if (found)
            {
                Select(best);
                selectionChangedFromViewport = true;
            }
            else
            {
                hasSelection = false;
            }
        }
    }

    void DrawEntityMarkers(ImDrawList* drawList)
    {
        ImGuiIO& io = ImGui::GetIO();
        world->Each<TransformComponent>([&](Entity e, TransformComponent& t)
        {
            if (world->Has<CameraComponent>(e)) return;
            ImVec2 s;
            if (!WorldToScreen(EditorMath::Translation(t.modelMatrix), s)) return;
            bool isSelected = hasSelection && selected == e;
            ImU32 color = isSelected ? IM_COL32(255, 170, 40, 255) : IM_COL32(220, 220, 220, 160);
            drawList->AddCircleFilled(s, isSelected ? 4.f : 3.f, color);
            drawList->AddCircle(s, isSelected ? 5.f : 4.f, IM_COL32(0, 0, 0, 160));

            float dx = s.x - io.MousePos.x, dy = s.y - io.MousePos.y;
            if (!io.WantCaptureMouse && dx * dx + dy * dy < 14.f * 14.f && drag.handle < 0)
            {
                std::string name = GetName(e);
                drawList->AddText(ImVec2(s.x + 8.f, s.y - 8.f), IM_COL32(255, 255, 255, 230), name.c_str());
            }
        });
    }

    static ImU32 AxisColor(int axis, bool highlighted, int alpha = 255)
    {
        if (highlighted) return IM_COL32(255, 215, 60, alpha);
        switch (axis)
        {
            case 0:  return IM_COL32(230, 70, 70, alpha);
            case 1:  return IM_COL32(110, 205, 60, alpha);
            default: return IM_COL32(70, 125, 245, alpha);
        }
    }

    // Retourne true si la souris survole (ou manipule) le gizmo
    bool UpdateAndDrawGizmo(ImDrawList* drawList)
    {
        using namespace EditorMath;

        ImGuiIO& io = ImGui::GetIO();
        TransformComponent& transform = world->Get<TransformComponent>(selected);

        // Si la selection a change pendant un drag, on l'annule
        if (drag.handle >= 0 && !(drag.entity == selected))
            drag.handle = -1;

        GizmoSpace space = gizmoOp == GizmoOp::Scale ? GizmoSpace::Local : gizmoSpace;

        Vector3D center;
        Vector3D axes[3];
        if (drag.handle >= 0)
        {
            // Pendant le drag le repere est fige (evite les oscillations)
            center = drag.center;
            for (int i = 0; i < 3; i++) axes[i] = drag.axes[i];
        }
        else
        {
            center = Translation(transform.modelMatrix);
            for (int i = 0; i < 3; i++)
                axes[i] = space == GizmoSpace::Local ? Normalize(Column(transform.modelMatrix, i), Axis(i)) : Axis(i);
        }

        float length = GizmoWorldLength(center);
        ImVec2 centerScreen;
        if (!WorldToScreen(center, centerScreen))
        {
            drag.handle = -1;
            return false;
        }

        Vector3D toCamera = Normalize(Sub(view.position, center), Mul(view.forward, -1.f));
        bool snapping = snapEnabled || io.KeyCtrl;

        // ---------------- Hover ----------------
        int hovered = -1;
        if (drag.handle < 0 && !io.WantCaptureMouse && MouseInViewport())
            hovered = PickHandle(center, axes, length, centerScreen, toCamera);

        // ---------------- Debut du drag ----------------
        if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            BeginDrag(hovered, transform, center, axes, space);

        // ---------------- Drag en cours ----------------
        if (drag.handle >= 0)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                ApplyDrag(transform, snapping);
            else
                drag.handle = -1;
        }

        int highlight = drag.handle >= 0 ? drag.handle : hovered;

        // ---------------- Dessin ----------------
        switch (gizmoOp)
        {
            case GizmoOp::Translate: DrawTranslateGizmo(drawList, center, axes, length, centerScreen, toCamera, highlight); break;
            case GizmoOp::Rotate:    DrawRotateGizmo(drawList, center, axes, length, centerScreen, highlight);              break;
            case GizmoOp::Scale:     DrawScaleGizmo(drawList, center, axes, length, centerScreen, toCamera, highlight);     break;
        }

        // Infos pendant la manipulation
        if (drag.handle >= 0)
        {
            char info[96];
            if (gizmoOp == GizmoOp::Translate)
                std::snprintf(info, sizeof(info), "%.3f  %.3f  %.3f", transform.position.x, transform.position.y, transform.position.z);
            else if (gizmoOp == GizmoOp::Rotate)
                std::snprintf(info, sizeof(info), "%.1f deg", RadToDeg(drag.angle));
            else
                std::snprintf(info, sizeof(info), "%.3f  %.3f  %.3f", transform.scale.x, transform.scale.y, transform.scale.z);
            drawList->AddText(ImVec2(centerScreen.x + 12.f, centerScreen.y + 12.f), IM_COL32(255, 255, 255, 240), info);
        }

        return hovered >= 0 || drag.handle >= 0;
    }

    // Indices de plans : 3 + i = plan perpendiculaire a l'axe i
    void PlaneQuad(const Vector3D& center, const Vector3D axes[3], float length, int normalAxis, Vector3D out[4]) const
    {
        using namespace EditorMath;
        const Vector3D& u = axes[(normalAxis + 1) % 3];
        const Vector3D& v = axes[(normalAxis + 2) % 3];
        float a0 = 0.18f * length, a1 = 0.42f * length;
        out[0] = Add(center, Add(Mul(u, a0), Mul(v, a0)));
        out[1] = Add(center, Add(Mul(u, a1), Mul(v, a0)));
        out[2] = Add(center, Add(Mul(u, a1), Mul(v, a1)));
        out[3] = Add(center, Add(Mul(u, a0), Mul(v, a1)));
    }

    int PickHandle(const Vector3D& center, const Vector3D axes[3], float length, ImVec2 centerScreen, const Vector3D& toCamera) const
    {
        using namespace EditorMath;
        const float threshold = 8.f;
        ImVec2 mouse = ImGui::GetIO().MousePos;
        int best = -1;
        float bestDist = threshold;

        if (gizmoOp == GizmoOp::Translate || gizmoOp == GizmoOp::Scale)
        {
            if (gizmoOp == GizmoOp::Scale)
            {
                float dx = mouse.x - centerScreen.x, dy = mouse.y - centerScreen.y;
                if (std::sqrt(dx * dx + dy * dy) < 9.f)
                    return 3; // uniforme
            }

            for (int i = 0; i < 3; i++)
            {
                if (std::fabs(Dot(axes[i], toCamera)) > 0.985f) continue; // axe pointant vers la camera
                ImVec2 end;
                if (!WorldToScreen(Add(center, Mul(axes[i], length)), end)) continue;
                float d = DistToSegment(mouse, centerScreen, end);
                if (d < bestDist) { bestDist = d; best = i; }
            }

            if (best < 0 && gizmoOp == GizmoOp::Translate)
            {
                for (int i = 0; i < 3; i++)
                {
                    if (std::fabs(Dot(axes[i], toCamera)) < 0.1f) continue; // plan vu par la tranche
                    Vector3D quad[4];
                    PlaneQuad(center, axes, length, i, quad);
                    ImVec2 q[4];
                    bool ok = true;
                    for (int k = 0; k < 4 && ok; k++) ok = WorldToScreen(quad[k], q[k]);
                    if (ok && PointInQuad(mouse, q))
                        return 3 + i;
                }
            }
        }
        else // Rotate
        {
            const int segments = 64;
            for (int i = 0; i < 3; i++)
            {
                const Vector3D& u = axes[(i + 1) % 3];
                const Vector3D& v = axes[(i + 2) % 3];
                ImVec2 prev;
                bool prevOk = false, prevFront = false;
                for (int s = 0; s <= segments; s++)
                {
                    float a = (2.f * PI * s) / segments;
                    Vector3D offset = Add(Mul(u, std::cos(a) * length), Mul(v, std::sin(a) * length));
                    bool front = Dot(offset, toCamera) >= -0.02f * length;
                    ImVec2 p;
                    bool ok = WorldToScreen(Add(center, offset), p);
                    if (ok && prevOk && front && prevFront)
                    {
                        float d = DistToSegment(mouse, prev, p);
                        if (d < bestDist) { bestDist = d; best = i; }
                    }
                    prev = p; prevOk = ok; prevFront = front;
                }
            }
        }
        return best;
    }

    void BeginDrag(int handle, const TransformComponent& transform, const Vector3D& center, const Vector3D axes[3], GizmoSpace space)
    {
        using namespace EditorMath;

        drag = DragState{};
        drag.handle        = handle;
        drag.op            = gizmoOp;
        drag.space         = space;
        drag.entity        = selected;
        drag.startPosition = transform.position;
        drag.startRotation = transform.rotation;
        drag.startScale    = transform.scale;
        drag.center        = center;
        drag.mouseStart    = ImGui::GetIO().MousePos;
        for (int i = 0; i < 3; i++) drag.axes[i] = axes[i];

        // parentWorld = model * local^-1  =>  parentWorld^-1 = local * model^-1
        drag.invParent = LocalMatrix(transform) * Inverse(transform.modelMatrix);

        Vector3D ro, rd;
        ScreenRay(ImGui::GetIO().MousePos, ro, rd);

        if (gizmoOp == GizmoOp::Translate)
        {
            if (handle < 3)
                drag.t0 = ClosestParamOnLine(ro, rd, center, axes[handle]);
            else if (!RayPlane(ro, rd, center, axes[handle - 3], drag.planeStart))
                drag.handle = -1;
        }
        else if (gizmoOp == GizmoOp::Rotate)
        {
            Vector3D hit;
            if (RayPlane(ro, rd, center, axes[handle], hit))
                drag.rotStart = Normalize(Sub(hit, center), axes[(handle + 1) % 3]);
            else
                drag.rotStart = axes[(handle + 1) % 3];
            drag.rotPrev = drag.rotStart;
        }
        else if (gizmoOp == GizmoOp::Scale && handle < 3)
        {
            drag.t0 = ClosestParamOnLine(ro, rd, center, axes[handle]);
            if (std::fabs(drag.t0) < 1e-4f)
                drag.t0 = 1e-4f;
        }
    }

    void ApplyDrag(TransformComponent& transform, bool snapping)
    {
        using namespace EditorMath;

        Vector3D ro, rd;
        ImVec2 mouse = ImGui::GetIO().MousePos;
        ScreenRay(mouse, ro, rd);

        if (drag.op == GizmoOp::Translate)
        {
            Vector3D delta = Vec(0.f, 0.f, 0.f);
            if (drag.handle < 3)
            {
                float dt = ClosestParamOnLine(ro, rd, drag.center, drag.axes[drag.handle]) - drag.t0;
                if (snapping) dt = Snap(dt, snapTranslate);
                delta = Mul(drag.axes[drag.handle], dt);
            }
            else
            {
                int n = drag.handle - 3;
                Vector3D hit;
                if (!RayPlane(ro, rd, drag.center, drag.axes[n], hit))
                    return;
                delta = Sub(hit, drag.planeStart);
                if (snapping)
                {
                    const Vector3D& u = drag.axes[(n + 1) % 3];
                    const Vector3D& v = drag.axes[(n + 2) % 3];
                    delta = Add(Mul(u, Snap(Dot(delta, u), snapTranslate)), Mul(v, Snap(Dot(delta, v), snapTranslate)));
                }
            }
            transform.position = TransformPoint(drag.invParent, Add(drag.center, delta));
        }
        else if (drag.op == GizmoOp::Rotate)
        {
            const Vector3D& axis = drag.axes[drag.handle];
            Vector3D hit;
            if (RayPlane(ro, rd, drag.center, axis, hit))
            {
                Vector3D current = Sub(hit, drag.center);
                if (Length(current) > 1e-5f)
                {
                    current = Normalize(current);
                    // Accumulation incrementale : permet de faire plusieurs tours
                    drag.angle += std::atan2(Dot(Cross(drag.rotPrev, current), axis), Dot(drag.rotPrev, current));
                    drag.rotPrev = current;
                }
            }
            float angle = snapping ? Snap(drag.angle, DegToRad(snapRotateDeg)) : drag.angle;

            Quaternion q;
            if (drag.space == GizmoSpace::Local)
            {
                q = drag.startRotation * Quaternion::FromAxisAngle(Axis(drag.handle), angle);
            }
            else
            {
                Vector3D parentAxis = Normalize(TransformDirection(drag.invParent, axis), axis);
                q = Quaternion::FromAxisAngle(parentAxis, angle) * drag.startRotation;
            }
            q.Normalize();
            transform.rotation = q;
        }
        else // Scale
        {
            if (drag.handle < 3)
            {
                float t = ClosestParamOnLine(ro, rd, drag.center, drag.axes[drag.handle]);
                float factor = t / drag.t0;
                float value = Get(drag.startScale, drag.handle) * factor;
                if (snapping) value = Snap(value, snapScale);
                if (std::fabs(value) < 1e-3f) value = value < 0.f ? -1e-3f : 1e-3f;
                Set(transform.scale, drag.handle, value);
                float start = Get(drag.startScale, drag.handle);
                drag.visualScale[drag.handle] = std::fabs(start) > 1e-6f ? value / start : 1.f;
            }
            else
            {
                float pixels = (mouse.x - drag.mouseStart.x) - (mouse.y - drag.mouseStart.y);
                float factor = std::max(0.01f, 1.f + pixels * 0.01f);
                if (snapping) factor = std::max(snapScale, Snap(factor, snapScale));
                transform.scale = Mul(drag.startScale, factor);
                for (float& s : drag.visualScale) s = factor;
            }
        }
    }

    void DrawArrow(ImDrawList* drawList, ImVec2 from, ImVec2 to, ImU32 color, float thickness) const
    {
        float dx = to.x - from.x, dy = to.y - from.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-3f) return;
        dx /= len; dy /= len;
        float headLength = std::min(14.f, len * 0.35f);
        ImVec2 base(to.x - dx * headLength, to.y - dy * headLength);
        ImVec2 perp(-dy * 5.5f, dx * 5.5f);
        drawList->AddLine(from, base, color, thickness);
        drawList->AddTriangleFilled(to, ImVec2(base.x + perp.x, base.y + perp.y), ImVec2(base.x - perp.x, base.y - perp.y), color);
    }

    void DrawTranslateGizmo(ImDrawList* drawList, const Vector3D& center, const Vector3D axes[3], float length,
                            ImVec2 centerScreen, const Vector3D& toCamera, int highlight) const
    {
        using namespace EditorMath;

        // Plans
        for (int i = 0; i < 3; i++)
        {
            if (std::fabs(Dot(axes[i], toCamera)) < 0.1f) continue;
            Vector3D quad[4];
            PlaneQuad(center, axes, length, i, quad);
            ImVec2 q[4];
            bool ok = true;
            for (int k = 0; k < 4 && ok; k++) ok = WorldToScreen(quad[k], q[k]);
            if (!ok) continue;
            bool hl = highlight == 3 + i;
            drawList->AddQuadFilled(q[0], q[1], q[2], q[3], AxisColor(i, hl, hl ? 140 : 70));
            drawList->AddQuad(q[0], q[1], q[2], q[3], AxisColor(i, hl, 220), 1.5f);
        }

        // Axes
        for (int i = 0; i < 3; i++)
        {
            if (std::fabs(Dot(axes[i], toCamera)) > 0.985f) continue;
            ImVec2 end;
            if (!WorldToScreen(Add(center, Mul(axes[i], length)), end)) continue;
            DrawArrow(drawList, centerScreen, end, AxisColor(i, highlight == i), highlight == i ? 4.f : 3.f);
        }
        drawList->AddCircleFilled(centerScreen, 3.5f, IM_COL32(240, 240, 240, 255));
    }

    void DrawRotateGizmo(ImDrawList* drawList, const Vector3D& center, const Vector3D axes[3], float length,
                         ImVec2 centerScreen, int highlight) const
    {
        using namespace EditorMath;
        const int segments = 64;
        Vector3D toCamera = Normalize(Sub(view.position, center), Mul(view.forward, -1.f));

        // Contour exterieur (silhouette)
        drawList->AddCircle(centerScreen, gizmoSizePx * 1.02f, IM_COL32(200, 200, 200, 50), 64, 1.f);

        for (int i = 0; i < 3; i++)
        {
            const Vector3D& u = axes[(i + 1) % 3];
            const Vector3D& v = axes[(i + 2) % 3];
            bool hl = highlight == i;
            ImVec2 prev;
            bool prevOk = false, prevFront = false;
            for (int s = 0; s <= segments; s++)
            {
                float a = (2.f * PI * s) / segments;
                Vector3D offset = Add(Mul(u, std::cos(a) * length), Mul(v, std::sin(a) * length));
                bool front = Dot(offset, toCamera) >= -0.02f * length;
                ImVec2 p;
                bool ok = WorldToScreen(Add(center, offset), p);
                if (ok && prevOk)
                {
                    if (front && prevFront)
                        drawList->AddLine(prev, p, AxisColor(i, hl), hl ? 3.5f : 2.5f);
                    else
                        drawList->AddLine(prev, p, AxisColor(i, false, 45), 1.f);
                }
                prev = p; prevOk = ok; prevFront = front;
            }
        }

        // Pendant la rotation : secteur angulaire
        if (drag.handle >= 0 && drag.op == GizmoOp::Rotate)
        {
            const Vector3D& axis = drag.axes[drag.handle];
            Vector3D start = drag.rotStart;
            Vector3D side = Cross(axis, start);
            float angle = drag.angle;
            int steps = std::clamp(static_cast<int>(std::fabs(angle) / (2.f * PI) * 64.f) + 1, 1, 256);
            ImVec2 prev = centerScreen;
            for (int s = 0; s <= steps; s++)
            {
                float a = angle * s / steps;
                Vector3D dir = Add(Mul(start, std::cos(a)), Mul(side, std::sin(a)));
                ImVec2 p;
                if (!WorldToScreen(Add(center, Mul(dir, length)), p)) continue;
                if (s > 0)
                    drawList->AddTriangleFilled(centerScreen, prev, p, IM_COL32(255, 215, 60, 50));
                prev = p;
            }
            ImVec2 startScreen, currentScreen;
            if (WorldToScreen(Add(center, Mul(start, length)), startScreen))
                drawList->AddLine(centerScreen, startScreen, IM_COL32(255, 255, 255, 160), 1.5f);
            Vector3D currentDir = Add(Mul(start, std::cos(angle)), Mul(side, std::sin(angle)));
            if (WorldToScreen(Add(center, Mul(currentDir, length)), currentScreen))
                drawList->AddLine(centerScreen, currentScreen, IM_COL32(255, 215, 60, 230), 2.f);
        }
        drawList->AddCircleFilled(centerScreen, 3.5f, IM_COL32(240, 240, 240, 255));
    }

    void DrawScaleGizmo(ImDrawList* drawList, const Vector3D& center, const Vector3D axes[3], float length,
                        ImVec2 centerScreen, const Vector3D& toCamera, int highlight) const
    {
        using namespace EditorMath;
        bool dragging = drag.handle >= 0 && drag.op == GizmoOp::Scale;

        for (int i = 0; i < 3; i++)
        {
            if (std::fabs(Dot(axes[i], toCamera)) > 0.985f) continue;
            float visual = dragging ? std::clamp(drag.visualScale[i], 0.05f, 10.f) : 1.f;
            ImVec2 end;
            if (!WorldToScreen(Add(center, Mul(axes[i], length * visual)), end)) continue;
            bool hl = highlight == i || highlight == 3;
            drawList->AddLine(centerScreen, end, AxisColor(i, hl), hl ? 4.f : 3.f);
            drawList->AddRectFilled(ImVec2(end.x - 5.f, end.y - 5.f), ImVec2(end.x + 5.f, end.y + 5.f), AxisColor(i, hl));
        }
        bool centerHl = highlight == 3;
        drawList->AddRectFilled(ImVec2(centerScreen.x - 6.f, centerScreen.y - 6.f), ImVec2(centerScreen.x + 6.f, centerScreen.y + 6.f),
                                centerHl ? IM_COL32(255, 215, 60, 255) : IM_COL32(230, 230, 230, 255));
    }

    // -----------------------------------------------------------------------------------------------------------------
    //  Donnees
    // -----------------------------------------------------------------------------------------------------------------
    Renderer* renderer    = nullptr;
    World*    world       = nullptr;
    bool      initialized = false;

    // Selection
    Entity selected{};
    bool   hasSelection = false;
    bool   selectionChangedFromViewport = false;

    // Cache hierarchie
    std::unordered_map<uint32_t, uint32_t>            aliveGenerations;
    std::unordered_map<uint32_t, std::vector<Entity>> childrenOf;
    std::vector<Entity>                               roots;

    // Operations differees (modifications structurelles hors iteration de l'UI)
    std::vector<std::function<void()>> deferred;

    // Ressources connues
    std::vector<NamedMesh>     meshLibrary;
    std::vector<NamedMaterial> materialLibrary;
    std::unordered_map<uint32_t, EulerEntry> eulerCache;
    std::string lastError;

    // UI
    ImGuiID dockspaceId = 0;
    ImVec2  viewportMin{ 0.f, 0.f };
    ImVec2  viewportMax{ 0.f, 0.f };
    bool    showHierarchy = true;
    bool    showInspector = true;
    bool    showStats     = true;
    bool    showMarkers   = true;
    bool    showDemo      = false;
    char    hierarchyFilter[64] = "";
    char    meshPathBuffer[260]    = "../../Ressources/Models/viking_room.obj";
    char    texturePathBuffer[260] = "../../Ressources/Textures/viking_room.png";
    bool    requestCreateModelPopup = false;
    Entity  createModelParent{};
    bool    createModelHasParent = false;

    // Gizmo
    GizmoOp    gizmoOp     = GizmoOp::Translate;
    GizmoSpace gizmoSpace  = GizmoSpace::World;
    bool       snapEnabled = false;
    float      snapTranslate = 0.5f;
    float      snapRotateDeg = 15.f;
    float      snapScale     = 0.1f;
    float      gizmoSizePx   = 90.f;
    DragState  drag;
    ViewInfo   view;
};
