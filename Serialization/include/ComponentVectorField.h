#pragma once

#include <sstream>
#include <string>
#include <vector>

#include "Component.h"
#include "Handle.h"
#include "ReferenceLookup.h"
#include "SerializedField.h"

class Entity;
std::string EntityGUIDOf(const Component *component); // defined in Entity.cpp

// Non-template base, so one editor drawer handles every std::vector<T*>.
class ComponentListField : public SerializedField
{
public:
    using SerializedField::SerializedField;

    const char *GetTypeName() const override { return "list<component>"; }

    virtual size_t Size() const = 0;
    virtual Component *Get(size_t i) const = 0;
    virtual bool Set(size_t i, Component *component) = 0; // false if wrong type
    virtual void Add() = 0;
    virtual void Remove(size_t i) = 0;
    virtual void Refresh() = 0;
    virtual const std::string &GetTypeHint() const = 0;
};

// std::vector<T*> or std::vector<Handle<T>> member (T derives from
// Component; Element is T* or Handle<T>), stored as an array of
// {"entity", "component"} GUID objects. Missing entries are dropped on load.
template <typename T, typename Element = T *>
class ComponentVectorField : public ComponentListField
{
public:
    ComponentVectorField(const char *name, std::vector<Element> *value, std::string typeHint)
        : ComponentListField(name), value(value), typeHint(std::move(typeHint))
    {
    }

    json Serialize() const override
    {
        json out = json::array();
        for (size_t i = 0; i < value->size(); ++i)
        {
            T *component = RawPointer((*value)[i]);
            const Ref ref = component ? RefOf(component) : (i < refs.size() ? refs[i] : Ref{});
            out.push_back(ReferenceLookup::ComponentRefToJson(ref.entity, ref.component));
        }
        return out;
    }

    bool Deserialize(const json &input) override
    {
        std::vector<Ref> parsed;

        if (input.is_array())
        {
            for (const json &element : input)
            {
                Ref ref;
                if (!ReferenceLookup::ParseComponentRef(element, ref.entity, ref.component))
                    return RejectValue(input, "an array of component references");
                parsed.push_back(ref);
            }
        }
        else if (input.is_string())
        {
            // Legacy v1: "entity|component;entity|component"
            std::stringstream ss(input.get<std::string>());
            std::string token;
            while (std::getline(ss, token, ';'))
            {
                Ref ref;
                if (!token.empty() && !ReferenceLookup::ParseComponentRef(json(token), ref.entity, ref.component))
                    return RejectValue(input, "a legacy component reference list");
                parsed.push_back(ref);
            }
        }
        else if (!input.is_null())
        {
            return RejectValue(input, "an array of component references");
        }

        refs = std::move(parsed);
        value->assign(refs.size(), Element{});
        return true;
    }

    void Resolve() override
    {
        std::vector<Element> resolved;
        std::vector<Ref> kept;
        for (const Ref &ref : refs)
        {
            if (T *typed = dynamic_cast<T *>(ReferenceLookup::FindComponent(ref.entity, ref.component)))
            {
                resolved.push_back(Element(typed));
                kept.push_back(ref);
            }
        }
        *value = std::move(resolved);
        refs = std::move(kept);
    }

    size_t Size() const override { return value->size(); }
    Component *Get(size_t i) const override { return RawPointer((*value)[i]); }

    bool Set(size_t i, Component *component) override
    {
        SyncSize();
        if (i >= value->size())
            return false;
        T *typed = dynamic_cast<T *>(component);
        if (component && !typed)
            return false;
        (*value)[i] = typed;
        refs[i] = typed ? RefOf(typed) : Ref{};
        return true;
    }

    void Add() override
    {
        value->push_back(Element{});
        SyncSize();
    }

    void Remove(size_t i) override
    {
        SyncSize();
        if (i >= value->size())
            return;
        value->erase(value->begin() + static_cast<std::ptrdiff_t>(i));
        refs.erase(refs.begin() + static_cast<std::ptrdiff_t>(i));
    }

    void Refresh() override
    {
        SyncSize();
        for (size_t i = 0; i < value->size(); ++i)
        {
            T *component = RawPointer((*value)[i]);
            if (component && !ReferenceLookup::IsLive(component))
            {
                (*value)[i] = Element{};
                component = nullptr;
            }

            if (component)
                refs[i] = RefOf(component);
            else if (!refs[i].component.empty())
                (*value)[i] = Element(dynamic_cast<T *>(ReferenceLookup::FindComponent(refs[i].entity, refs[i].component)));
        }
    }

    const std::string &GetTypeHint() const override { return typeHint; }

private:
    struct Ref
    {
        std::string entity;
        std::string component;
    };

    static Ref RefOf(const T *component)
    {
        return {EntityGUIDOf(component), component->GetGUID()};
    }

    void SyncSize() { refs.resize(value->size()); }

    std::vector<Element> *value;
    std::string typeHint;
    std::vector<Ref> refs; // parallel to *value
};
