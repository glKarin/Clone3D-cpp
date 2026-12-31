#include "cvar.h"

#include <string>
#include <unordered_map>
#include <algorithm>
#include <iterator>

namespace c3d
{
    class CvarInternal
    {
    public:
        CvarInternal(const char *name, const char *value, int flags = 0);

        const char * GetName() const
        {
            return name.c_str();
        }
        const char * GetDefaultValue() const
        {
            return defaultValue.c_str();
        }
        float GetFloat() const;
        int GetInteger() const;
        bool GetBool() const;
        const char * GetString() const;
        void SetFloat(float value);
        void SetInteger(int value);
        void SetBool(bool value);
        void SetString(const char *value);
        bool HasFlag(int flag) const
        {
            return (flags & flag) != 0;
        }
        bool AllowModified() const
        {
            return !HasFlag(CVAR_READONLY);
        }
        void AddFlags(int f)
        {
            flags |= f;
        }
        void RemoveFlags(int f)
        {
            flags &= ~f;
        }

    private:
        std::string name{};
        std::string defaultValue{};
        int flags{};
        std::string value{};
        int ivalue{};
        float fvalue{};
        bool bvalue{};
    };

    class CvarSystemLocal : public CvarSystem
    {
    public:
        CvarSystemLocal() = default;
        ~CvarSystemLocal();
        float GetFloat(const char *name, float defValue = 0.0f) const override;
        int GetInteger(const char *name, int defValue = 0) const override;
        bool GetBool(const char *name, bool defValue = false) const override;
        const char * GetString(const char *name, const char *defValue = "") const override;
        void SetFloat(const char *name, float value) override;
        void SetInteger(const char *name, int value) override;
        void SetBool(const char *name, bool value) override;
        void SetString(const char *name, const char *value) override;
        int Num() const override
        {
            return (int)cvars.size();
        }
        Cvar GetCvar(int i) override;
        std::vector<Cvar> GetCvars(int flags = 0, int excludeFlags = 0) override;
        void AddFlags(int flags, int searchFlags = 0, int excludeFlags = 0) override;

    private:
        CvarInternal * operator[](const char *name);
        const CvarInternal * operator[](const char *name) const;
        CvarInternal * FindOrCreate(const char *name, const char *value, int flags = 0);

    private:
        std::unordered_map<std::string, CvarInternal *> cvars{};
        std::vector<std::string> cvarNames{};

        friend class Cvar;
    };

    CvarSystemLocal cvarSystemLocal;
    CvarSystem * cvarSystem = &cvarSystemLocal;
};



c3d::CvarSystemLocal::~CvarSystemLocal()
{
    for (auto &[_, value] : cvars)
    {
        delete value;
    }
    cvars.clear();
}

c3d::Cvar c3d::CvarSystemLocal::GetCvar(int i)
{
    auto &name = cvarNames.at(i);
    return { cvars[name] };
}

std::vector<c3d::Cvar> c3d::CvarSystemLocal::GetCvars(int flags, int excludeFlags)
{
    std::vector<std::string> names;
    std::copy_if(cvarNames.begin(), cvarNames.end(), std::back_inserter(names), [flags, excludeFlags, this](auto &x)
    {
        return (!flags || cvars[x]->HasFlag(flags)) && (!excludeFlags || !cvars[x]->HasFlag(excludeFlags));
    });
    std::vector<Cvar> list;
    for (auto &name : names)
        list.push_back({cvars[name]});
    return list;
}

void c3d::CvarSystemLocal::AddFlags(int flags, int searchFlags, int excludeFlags)
{
    auto &&list = GetCvars(searchFlags, excludeFlags);
    for (auto &cvar : list)
        cvar.internalCvar->AddFlags(flags);
}

c3d::CvarInternal * c3d::CvarSystemLocal::operator[](const char *name)
{
    auto itor = cvars.find(name);
    return itor != cvars.end() ? itor->second : nullptr;
}

const c3d::CvarInternal * c3d::CvarSystemLocal::operator[](const char *name) const
{
    auto itor = cvars.find(name);
    return itor != cvars.end() ? itor->second : nullptr;
}

c3d::CvarInternal * c3d::CvarSystemLocal::FindOrCreate(const char *name, const char *value, int flags)
{
    auto ptr = operator[](name);
    if (ptr)
        return ptr;
    ptr = new CvarInternal(name, value, flags);
    cvars[name] = ptr;
    cvarNames.emplace_back(name);
    return ptr;
}

const char * c3d::CvarSystemLocal::GetString(const char *name, const char *defValue) const
{
    auto ptr = operator[](name);
    return ptr ? ptr->GetString() : defValue;
}

int c3d::CvarSystemLocal::GetInteger(const char *name, int defValue) const
{
    auto ptr = operator[](name);
    return ptr ? ptr->GetInteger() : defValue;
}

float c3d::CvarSystemLocal::GetFloat(const char *name, float defValue) const
{
    auto ptr = operator[](name);
    return ptr ? ptr->GetFloat() : defValue;
}

bool c3d::CvarSystemLocal::GetBool(const char *name, bool defValue) const
{
    auto ptr = operator[](name);
    return ptr ? ptr->GetBool() : defValue;
}

void c3d::CvarSystemLocal::SetFloat(const char *name, float value)
{
    auto ptr = FindOrCreate(name, "", CVAR_CUSTOM);
    ptr->SetFloat(value);
}

void c3d::CvarSystemLocal::SetInteger(const char *name, int value)
{
    auto ptr = FindOrCreate(name, "", CVAR_CUSTOM);
    ptr->SetInteger(value);
}

void c3d::CvarSystemLocal::SetBool(const char *name, bool value)
{
    auto ptr = FindOrCreate(name, "", CVAR_CUSTOM);
    ptr->SetBool(value);
}

void c3d::CvarSystemLocal::SetString(const char *name, const char *value)
{
    auto ptr = FindOrCreate(name, "", CVAR_CUSTOM);
    ptr->SetString(value);
}



c3d::Cvar::Cvar(const char *name, const char *value, int flags)
    : internalCvar{}
{
    internalCvar = cvarSystemLocal.FindOrCreate(name, value, flags);
}

c3d::Cvar::Cvar(CvarInternal *internalCvar)
    : internalCvar{internalCvar}
{
}

const char * c3d::Cvar::GetName() const
{
    return internalCvar->GetName();
}

const char * c3d::Cvar::GetDefaultValue() const
{
    return internalCvar->GetDefaultValue();
}

const char * c3d::Cvar::GetString() const
{
    return internalCvar->GetString();
}

int c3d::Cvar::GetInteger() const
{
    return internalCvar->GetInteger();
}

float c3d::Cvar::GetFloat() const
{
    return internalCvar->GetFloat();
}

bool c3d::Cvar::GetBool() const
{
    return internalCvar->GetBool();
}

void c3d::Cvar::SetString(const char* val)
{
    internalCvar->SetString(val);
}

void c3d::Cvar::SetInteger(int val)
{
    internalCvar->SetInteger(val);
}

void c3d::Cvar::SetFloat(float val)
{
    internalCvar->SetFloat(val);
}

void c3d::Cvar::SetBool(bool val)
{
    internalCvar->SetBool(val);
}

bool c3d::Cvar::HasFlag(int flag) const
{
    return internalCvar->HasFlag(flag);
}



c3d::CvarInternal::CvarInternal(const char *name, const char *val, int flags)
    : name{name},
    defaultValue{val},
    flags{flags}
{
    value = val;
    if (!value.empty())
    {
        ivalue = std::stoi(value);
        fvalue = std::stof(value);
        bvalue = ivalue != 0;
    }
    else
    {
        ivalue = 0;
        fvalue = 0.0f;
        bvalue = false;
    }
}

const char * c3d::CvarInternal::GetString() const
{
    return value.c_str();
}

int c3d::CvarInternal::GetInteger() const
{
    return ivalue;
}

float c3d::CvarInternal::GetFloat() const
{
    return fvalue;
}

bool c3d::CvarInternal::GetBool() const
{
    return bvalue;
}

void c3d::CvarInternal::SetString(const char* val)
{
    if (!AllowModified())
        return;
    if (value != val)
    {
        value = val;
        if (!value.empty())
        {
            ivalue = std::stoi(value);
            fvalue = std::stof(value);
            bvalue = ivalue != 0;
        }
        else
        {
            ivalue = 0;
            fvalue = 0.0f;
            bvalue = false;
        }
    }
}

void c3d::CvarInternal::SetInteger(int val)
{
    if (!AllowModified())
        return;
    if (ivalue != val)
    {
        ivalue = val;
        fvalue = val;
        bvalue = ivalue != 0;
        value = std::to_string(ivalue);
    }
}

void c3d::CvarInternal::SetFloat(float val)
{
    if (!AllowModified())
        return;
    if (fvalue != val)
    {
        fvalue = val;
        ivalue = floor(val);
        bvalue = ivalue != 0;
        value = std::to_string(fvalue);
    }
}

void c3d::CvarInternal::SetBool(bool val)
{
    if (!AllowModified())
        return;
    if (bvalue != val)
    {
        bvalue = val;
        ivalue = bvalue ? 1 : 0;
        fvalue = ivalue;
        value = std::to_string(ivalue);
    }
}
