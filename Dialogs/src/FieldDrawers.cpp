#include "FieldDrawers.h"

#include <filesystem>
#include <string>
#include <type_traits>
#include <vector>

#include "imgui.h"

#include "AssetRefField.h"
#include "ComponentRefField.h"
#include "ComponentTypeRegistry.h"
#include "ComponentVectorField.h"
#include "DynamicVectorField.h"
#include "Engine.h"
#include "Entity.h"
#include "EntityRefField.h"
#include "EntityVectorField.h"
#include "MathVectorField.h"
#include "PrimitiveField.h"
#include "SerializableScript.h"
#include "Vector2.h"

namespace
{
    // ---- shared helpers ------------------------------------------------------

    std::string WidgetID(const SerializedField &field, const FieldDrawContext &ctx)
    {
        return "##" + std::string(field.GetName()) + "##" + ctx.fieldId;
    }

    void NotifyChanged(const SerializedField &field, const FieldDrawContext &ctx)
    {
        if (ctx.script)
            ctx.script->NotifyFieldChanged(field.GetName());
    }

    // Dragging an entity selects it; put the inspected entity back afterwards.
    void KeepInspectedEntitySelected(const FieldDrawContext &ctx)
    {
        if (ctx.entity && Engine::get().GetManager())
            Engine::get().GetManager()->SetSelectedEntity(ctx.entity);
    }

    const ImVec4 kLinkedColor(0.1f, 0.25f, 0.1f, 1.0f);
    const ImVec4 kEmptyColor(0.15f, 0.18f, 0.25f, 1.0f);
    const ImVec4 kMissingColor(0.35f, 0.1f, 0.1f, 1.0f);

    // An entity dropped onto the widget (ENTITY payload), or a prefab dropped
    // (PREFAB payload) which is spawned first. nullptr if nothing was dropped.
    Entity *AcceptEntityDrop()
    {
        Entity *result = nullptr;
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("ENTITY"))
            {
                result = *static_cast<Entity **>(payload->Data);
            }
            else if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("PREFAB"))
            {
                if (const char *path = static_cast<const char *>(payload->Data))
                    result = Engine::get().SpawnPrefab(path, Vector2F(0, 0));
            }
            ImGui::EndDragDropTarget();
        }
        return result;
    }

    // An entity dropped onto the widget (ENTITY payload only).
    Entity *AcceptEntityOnlyDrop()
    {
        Entity *result = nullptr;
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("ENTITY"))
                result = *static_cast<Entity **>(payload->Data);
            ImGui::EndDragDropTarget();
        }
        return result;
    }

    // First component of `entity` matching the type hint. With no hint, the
    // always-present Transform (and legacy EditorSprite) are skipped so a drop picks the
    // component the user most likely meant.
    template <typename Accept>
    void ForEachCandidateComponent(Entity *entity, const std::string &typeHint, Accept &&accept)
    {
        for (const auto *list : {&entity->GetComponents(), &entity->GetUnvalidatedComponents()})
        {
            for (const auto &component : *list)
            {
                if (!component)
                    continue;
                const std::string typeName = ComponentTypeName(typeid(*component));
                if (typeHint.empty() ? (typeName == "Transform" || typeName == "EditorSprite") : typeName != typeHint)
                    continue;
                if (accept(component.get()))
                    return;
            }
        }
    }

    std::string ComponentLabel(Component *component)
    {
        if (!component || !component->entity)
            return "Drop component here...";
        return ComponentTypeName(typeid(*component)) + " (" + component->entity->GetName() + ")";
    }

    // ---- primitives ----------------------------------------------------------

    template <typename T>
    void DrawPrimitive(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<PrimitiveField<T> *>(&f);
        if (!field)
            return;

        T *value = field->Value();
        const std::string id = WidgetID(f, ctx);

        ImGui::Text("%s", f.GetName());
        ImGui::SetNextItemWidth(-1);

        bool changed = false;
        if constexpr (std::is_same_v<T, int>)
        {
            changed = ImGui::InputInt(id.c_str(), value);
        }
        else if constexpr (std::is_same_v<T, unsigned int>)
        {
            changed = ImGui::InputScalar(id.c_str(), ImGuiDataType_U32, value);
        }
        else if constexpr (std::is_same_v<T, float>)
        {
            changed = ImGui::InputFloat(id.c_str(), value);
        }
        else if constexpr (std::is_same_v<T, bool>)
        {
            changed = ImGui::Checkbox(id.c_str(), value);
        }
        else if constexpr (std::is_same_v<T, std::string>)
        {
            char buffer[256]{};
            value->copy(buffer, sizeof(buffer) - 1); // always NUL-terminated
            if (ImGui::InputText(id.c_str(), buffer, sizeof(buffer)))
            {
                *value = buffer;
                changed = true;
            }
        }

        if (changed)
            NotifyChanged(f, ctx);
    }

    // ---- Vector2/3/4 ---------------------------------------------------------

    template <typename T, typename Derived>
    void DrawMathVector(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<MathVectorField<T, Derived> *>(&f);
        if (!field)
            return;

        constexpr size_t n = MathVectorField<T, Derived>::Size;
        T *data = field->Data();
        const std::string id = WidgetID(f, ctx);

        ImGui::Text("%s", f.GetName());
        ImGui::SetNextItemWidth(-1);

        bool changed = false;
        if constexpr (std::is_same_v<T, int>)
            changed = ImGui::InputScalarN(id.c_str(), ImGuiDataType_S32, data, static_cast<int>(n));
        else
            changed = ImGui::InputScalarN(id.c_str(), ImGuiDataType_Float, data, static_cast<int>(n));

        if (changed)
            NotifyChanged(f, ctx);
    }

    // ---- std::vector<T> ------------------------------------------------------

    template <typename T>
    void DrawDynamicVector(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<DynamicVectorField<T> *>(&f);
        if (!field)
            return;

        std::vector<T> &values = *field->Values();
        bool changed = false;
        int removeIndex = -1;

        ImGui::Text("%s", f.GetName());

        for (size_t i = 0; i < values.size(); ++i)
        {
            ImGui::PushID((ctx.fieldId + "_" + std::to_string(i)).c_str());

            ImGui::Text("%d.", static_cast<int>(i + 1));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-40);

            if constexpr (std::is_same_v<T, int>)
            {
                changed |= ImGui::InputInt("##value", &values[i]);
            }
            else if constexpr (std::is_same_v<T, float>)
            {
                changed |= ImGui::InputFloat("##value", &values[i]);
            }
            else if constexpr (std::is_same_v<T, bool>)
            {
                bool temp = values[i]; // std::vector<bool> has no bool&
                if (ImGui::Checkbox("##value", &temp))
                {
                    values[i] = temp;
                    changed = true;
                }
            }
            else if constexpr (std::is_same_v<T, std::string>)
            {
                char buffer[256]{};
                values[i].copy(buffer, sizeof(buffer) - 1);
                if (ImGui::InputText("##value", buffer, sizeof(buffer)))
                {
                    values[i] = buffer;
                    changed = true;
                }
            }
            else if constexpr (std::is_same_v<T, Vector2F>)
            {
                changed |= ImGui::InputFloat2("##value", &values[i].x);
            }

            ImGui::SameLine();
            if (ImGui::Button("X"))
                removeIndex = static_cast<int>(i);

            ImGui::PopID();
        }

        if (removeIndex >= 0)
        {
            values.erase(values.begin() + removeIndex);
            changed = true;
        }

        if (ImGui::Button(("+ Add##" + ctx.fieldId).c_str(), ImVec2(-1, 0)))
        {
            values.push_back(T{});
            changed = true;
        }

        if (changed)
            NotifyChanged(f, ctx);
    }

    // ---- references ----------------------------------------------------------

    void DrawEntityRef(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<EntityRefField *>(&f);
        if (!field)
            return;

        field->Refresh();
        Entity *entity = field->Get();

        const std::string label = entity ? "-> " + entity->GetName() : field->IsMissing() ? "NOT FOUND" : "Drop entity here...";
        const ImVec4 color = entity ? kLinkedColor : field->IsMissing() ? kMissingColor : kEmptyColor;

        ImGui::Text("%s", f.GetName());
        ImGui::PushStyleColor(ImGuiCol_Button, color);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x + 0.05f, color.y + 0.05f, color.z + 0.1f, 1.0f));
        ImGui::Button((label + "##" + ctx.fieldId).c_str(), ImVec2(-1, 0));
        ImGui::PopStyleColor(2);

        if (Entity *dropped = AcceptEntityDrop())
        {
            field->Set(dropped);
            KeepInspectedEntitySelected(ctx);
            NotifyChanged(f, ctx);
        }

        if (ImGui::BeginPopupContextItem(("##ctx" + ctx.fieldId).c_str()))
        {
            if (ImGui::MenuItem("Clear"))
            {
                field->Set(nullptr);
                NotifyChanged(f, ctx);
            }
            ImGui::EndPopup();
        }
    }

    void DrawComponentRef(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<ComponentRefField *>(&f);
        if (!field)
            return;

        field->Refresh();
        Component *component = field->Get();

        const std::string label = component ? ComponentLabel(component) : field->IsMissing() ? "NOT FOUND" : "Drop component here...";
        const ImVec4 color = component ? kLinkedColor : field->IsMissing() ? kMissingColor : kEmptyColor;

        ImGui::Text("%s", f.GetName());
        ImGui::PushStyleColor(ImGuiCol_Button, color);
        ImGui::Button((label + "##" + ctx.fieldId).c_str(), ImVec2(-1, 0));
        ImGui::PopStyleColor();

        if (Entity *dropped = AcceptEntityOnlyDrop())
        {
            bool assigned = false;
            ForEachCandidateComponent(dropped, field->GetTypeHint(), [&](Component *candidate) {
                assigned = field->Set(candidate);
                return assigned;
            });
            if (assigned)
            {
                KeepInspectedEntitySelected(ctx);
                NotifyChanged(f, ctx);
            }
        }

        if (ImGui::BeginPopupContextItem(("##ctx" + ctx.fieldId).c_str()))
        {
            if (ImGui::MenuItem("Clear"))
            {
                field->Set(nullptr);
                NotifyChanged(f, ctx);
            }
            ImGui::EndPopup();
        }
    }

    void DrawEntityList(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<EntityVectorField *>(&f);
        if (!field)
            return;

        field->Refresh();
        bool changed = false;
        int removeIndex = -1;

        ImGui::Text("%s", f.GetName());

        for (size_t i = 0; i < field->Size(); ++i)
        {
            ImGui::PushID((ctx.fieldId + "_" + std::to_string(i)).c_str());

            ImGui::Text("%d.", static_cast<int>(i + 1));
            ImGui::SameLine();

            Entity *entity = field->Get(i);
            ImGui::Button(entity ? ("-> " + entity->GetName()).c_str() : "Drop entity here...", ImVec2(-40, 0));

            if (Entity *dropped = AcceptEntityDrop())
            {
                field->Set(i, dropped);
                changed = true;
            }

            ImGui::SameLine();
            if (ImGui::Button("X"))
                removeIndex = static_cast<int>(i);

            ImGui::PopID();
        }

        if (removeIndex >= 0)
        {
            field->Remove(static_cast<size_t>(removeIndex));
            changed = true;
        }

        if (ImGui::Button(("+ Add##" + ctx.fieldId).c_str(), ImVec2(-1, 0)))
        {
            field->Add();
            changed = true;
        }

        if (changed)
            NotifyChanged(f, ctx);
    }

    void DrawComponentList(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<ComponentListField *>(&f);
        if (!field)
            return;

        field->Refresh();
        bool changed = false;
        int removeIndex = -1;

        ImGui::Text("%s", f.GetName());

        for (size_t i = 0; i < field->Size(); ++i)
        {
            ImGui::PushID((ctx.fieldId + "_" + std::to_string(i)).c_str());

            ImGui::Text("%d.", static_cast<int>(i + 1));
            ImGui::SameLine();
            ImGui::Button(ComponentLabel(field->Get(i)).c_str(), ImVec2(-40, 0));

            if (Entity *dropped = AcceptEntityOnlyDrop())
            {
                ForEachCandidateComponent(dropped, field->GetTypeHint(), [&](Component *candidate) {
                    const bool assigned = field->Set(i, candidate);
                    changed |= assigned;
                    return assigned;
                });
            }

            ImGui::SameLine();
            if (ImGui::Button("X"))
                removeIndex = static_cast<int>(i);

            ImGui::PopID();
        }

        if (removeIndex >= 0)
        {
            field->Remove(static_cast<size_t>(removeIndex));
            changed = true;
        }

        if (ImGui::Button(("+ Add##" + ctx.fieldId).c_str(), ImVec2(-1, 0)))
        {
            field->Add();
            changed = true;
        }

        if (changed)
            NotifyChanged(f, ctx);
    }

    void DrawAsset(SerializedField &f, const FieldDrawContext &ctx)
    {
        auto *field = dynamic_cast<AssetRefField *>(&f);
        if (!field || !field->Get())
            return;

        AssetReference *asset = field->Get();
        const std::string &path = asset->GetPath();
        const std::string label = path.empty() ? "None (drop asset here)" : std::filesystem::path(path).filename().string();

        ImGui::Text("%s", f.GetName());
        ImGui::PushStyleColor(ImGuiCol_Button, path.empty() ? kEmptyColor : kLinkedColor);
        ImGui::Button((label + "##" + ctx.fieldId).c_str(), ImVec2(-1, 24));
        ImGui::PopStyleColor();

        if (ImGui::BeginDragDropTarget())
        {
            const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("ASSET_PATH");
            if (!payload)
                payload = ImGui::AcceptDragDropPayload("PREFAB");

            if (payload)
            {
                if (const char *droppedPath = static_cast<const char *>(payload->Data))
                {
                    asset->SetPath(droppedPath);
                    NotifyChanged(f, ctx);
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (ImGui::BeginPopupContextItem(("##ctx" + ctx.fieldId).c_str()))
        {
            if (ImGui::MenuItem("Clear"))
            {
                asset->SetPath("");
                NotifyChanged(f, ctx);
            }
            ImGui::EndPopup();
        }
    }

    // ---- fallback ------------------------------------------------------------

    void DrawFallback(SerializedField &f, const FieldDrawContext &)
    {
        ImGui::Text("%s", f.GetName());
        ImGui::TextDisabled("%s (no drawer): %s", f.GetTypeName(), f.Serialize().dump().c_str());
    }
}

FieldDrawerRegistry &FieldDrawerRegistry::get()
{
    static FieldDrawerRegistry instance;
    return instance;
}

FieldDrawerRegistry::FieldDrawerRegistry()
{
    Register("int", DrawPrimitive<int>);
    Register("uint", DrawPrimitive<unsigned int>);
    Register("float", DrawPrimitive<float>);
    Register("bool", DrawPrimitive<bool>);
    Register("string", DrawPrimitive<std::string>);

    Register("vec2i", DrawMathVector<int, Vector2I>);
    Register("vec2f", DrawMathVector<float, Vector2F>);
    Register("vec3i", DrawMathVector<int, Vector3I>);
    Register("vec3f", DrawMathVector<float, Vector3F>);
    Register("vec4i", DrawMathVector<int, Vector4I>);
    Register("vec4f", DrawMathVector<float, Vector4F>);

    Register("list<int>", DrawDynamicVector<int>);
    Register("list<float>", DrawDynamicVector<float>);
    Register("list<bool>", DrawDynamicVector<bool>);
    Register("list<string>", DrawDynamicVector<std::string>);
    Register("list<vec2f>", DrawDynamicVector<Vector2F>);

    Register("entity_ref", DrawEntityRef);
    Register("component_ref", DrawComponentRef);
    Register("list<entity>", DrawEntityList);
    Register("list<component>", DrawComponentList);
    Register("asset", DrawAsset);
}

void FieldDrawerRegistry::Register(const std::string &typeName, Drawer drawer)
{
    drawers[typeName] = std::move(drawer);
}

bool FieldDrawerRegistry::Has(const std::string &typeName) const
{
    return drawers.count(typeName) != 0;
}

void FieldDrawerRegistry::Draw(SerializedField &field, const FieldDrawContext &context) const
{
    auto it = drawers.find(field.GetTypeName());
    if (it != drawers.end())
        it->second(field, context);
    else
        DrawFallback(field, context);
}
