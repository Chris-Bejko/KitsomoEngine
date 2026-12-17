#include "ComponentInspectors.h"

#include "imgui.h"

#include "AudioSource.h"
#include "Canvas.h"
#include "Collider.h"
#include "ColliderEditTool.h"
#include "ComponentTypeRegistry.h"
#include "PolygonCollider.h"
#include "UIButton.h"

namespace
{
    const ImVec4 kHeading(0.4f, 0.7f, 1.0f, 1.0f);
    const ImVec4 kMuted(0.7f, 0.7f, 0.7f, 1.0f);

    void DrawAudioSource(Component &c, Entity *)
    {
        auto &audio = static_cast<AudioSource &>(c);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kMuted, "Playback Controls");

        const float buttonWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2) / 3.0f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.5f, 0.2f, 1.0f));
        if (ImGui::Button("Play", ImVec2(buttonWidth, 0)))
            audio.Play();
        ImGui::PopStyleColor();

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.5f, 0.2f, 1.0f));
        if (ImGui::Button("Pause", ImVec2(buttonWidth, 0)))
            audio.Pause();
        ImGui::PopStyleColor();

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
        if (ImGui::Button("Stop", ImVec2(buttonWidth, 0)))
            audio.Stop();
        ImGui::PopStyleColor();

        ImGui::Spacing();
        if (audio.IsPlaying())
            ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "Status: Playing");
        else if (audio.IsPaused())
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.2f, 1.0f), "Status: Paused");
        else
            ImGui::TextColored(kMuted, "Status: Stopped");

        ImGui::TextColored(kMuted, "Audio Duration: %.2f s", audio.GetDuration());
        ImGui::TextColored(kMuted, "Playing Offset: %.2f s", audio.GetPlayingOffset());

        if (audio.HasAudio())
            ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "File: %s", audio.GetAudioName().c_str());
        else
            ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "No audio file loaded");
    }

    void DrawCanvas(Component &c, Entity *)
    {
        auto &canvas = static_cast<Canvas &>(c);

        ImGui::Separator();
        ImGui::TextColored(kHeading, "Render Mode");
        if (ImGui::RadioButton("Screen Space", canvas.GetRenderMode() == CanvasRenderMode::ScreenSpace))
            canvas.SetRenderMode(CanvasRenderMode::ScreenSpace);
        ImGui::SameLine();
        if (ImGui::RadioButton("World Space", canvas.GetRenderMode() == CanvasRenderMode::WorldSpace))
            canvas.SetRenderMode(CanvasRenderMode::WorldSpace);

        ImGui::Separator();
        ImGui::TextColored(kHeading, "Scale Mode");
        if (ImGui::RadioButton("Constant Pixel Size", canvas.GetScaleMode() == CanvasScaleMode::ConstantPixelSize))
            canvas.SetScaleMode(CanvasScaleMode::ConstantPixelSize);
        ImGui::SameLine();
        if (ImGui::RadioButton("Scale With Screen", canvas.GetScaleMode() == CanvasScaleMode::ScaleWithScreenSize))
            canvas.SetScaleMode(CanvasScaleMode::ScaleWithScreenSize);

        if (canvas.GetScaleMode() == CanvasScaleMode::ScaleWithScreenSize)
        {
            const Vector2F reference = canvas.GetReferenceResolution();
            ImGui::Text("Reference: %.0f x %.0f", reference.x, reference.y);
            ImGui::Text("Scale Factor: %.3f", canvas.GetScaleFactor());
        }
    }

    void DrawUIButton(Component &c, Entity *)
    {
        auto &button = static_cast<UIButton &>(c);

        ImGui::Separator();
        ImGui::TextColored(kHeading, "Button Settings");
        bool interactable = button.IsInteractable();
        if (ImGui::Checkbox("Interactable", &interactable))
            button.SetInteractable(interactable);
    }

    // Box and circle colliders: one toggle into the viewport's edit mode.
    void DrawColliderEditToggle(Component &c, Entity *)
    {
        auto &collider = static_cast<Collider &>(c);
        ColliderEditTool &tool = ColliderEditTool::get();

        if (tool.IsEditing(&collider))
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.5f, 0.1f, 1.0f));
            if (ImGui::Button("Stop Editing", ImVec2(-1, 24)))
                tool.End();
            ImGui::PopStyleColor();
            ImGui::TextColored(kMuted, "Right-drag the outline in the viewport");
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.4f, 0.7f, 1.0f));
            if (ImGui::Button("Edit Collider", ImVec2(-1, 24)))
                tool.Begin(&collider);
            ImGui::PopStyleColor();
        }
    }

    void DrawPolygonCollider(Component &c, Entity *)
    {
        auto &polygon = static_cast<PolygonCollider &>(c);
        ColliderEditTool &tool = ColliderEditTool::get();

        if (!tool.IsEditing(&polygon))
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.4f, 0.7f, 1.0f));
            if (ImGui::Button("Edit Polygon", ImVec2(-1, 24)))
                tool.Begin(&polygon);
            ImGui::PopStyleColor();
            return;
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.5f, 0.1f, 1.0f));
        if (ImGui::Button("Stop Editing", ImVec2(-1, 24)))
            tool.End();
        ImGui::PopStyleColor();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.3f, 0.1f, 1.0f));
        if (ImGui::Button("+ Add Vertex", ImVec2(-1, 24)))
            tool.SetAddingVertex(!tool.IsAddingVertex());
        ImGui::PopStyleColor();

        if (tool.IsAddingVertex())
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "Left-click in viewport to place vertex");
        ImGui::TextColored(kMuted, "Right-drag a vertex to move it");

        const size_t vertexCount = polygon.GetLocalVertices().size();
        if (vertexCount > 3)
            ImGui::TextColored(kMuted, "Ctrl + Right-click vertex to delete");
        ImGui::Text("Vertices: %zu", vertexCount);
    }
}

ComponentInspectorRegistry &ComponentInspectorRegistry::get()
{
    static ComponentInspectorRegistry instance;
    return instance;
}

ComponentInspectorRegistry::ComponentInspectorRegistry()
{
    Register("AudioSource", DrawAudioSource);
    Register("Canvas", DrawCanvas);
    Register("UIButton", DrawUIButton);
    Register("BoxCollider", DrawColliderEditToggle);
    Register("CircleCollider", DrawColliderEditToggle);
    Register("PolygonCollider", DrawPolygonCollider);
}

void ComponentInspectorRegistry::Register(const std::string &componentType, Extension extension)
{
    extensions[componentType] = std::move(extension);
}

void ComponentInspectorRegistry::DrawExtras(Component &component, Entity *owner) const
{
    auto it = extensions.find(ComponentTypeName(typeid(component)));
    if (it != extensions.end())
        it->second(component, owner);
}
