#ifndef CLONE3D_CPP_CVAR_H
#define CLONE3D_CPP_CVAR_H

#include <vector>

namespace c3d
{
    enum {
        CVAR_ARCHIVE = 1,
        CVAR_INIT = 1 << 1,
        CVAR_READONLY = 1 << 2,
        CVAR_CUSTOM = 1 << 3,
    };
    class Cvar
    {
    public:
        Cvar(const char *name, const char *value, int flags = 0);

        const char * GetName() const;
        const char * GetDefaultValue() const;
        float GetFloat() const;
        int GetInteger() const;
        bool GetBool() const;
        const char * GetString() const;
        void SetFloat(float value);
        void SetInteger(int value);
        void SetBool(bool value);
        void SetString(const char *value);
        bool HasFlag(int flag) const;
        operator float() const
        {
            return GetFloat();
        }
        operator int() const
        {
            return GetInteger();
        }
        operator bool() const
        {
            return GetBool();
        }
        operator const char *() const {
            return GetString();
        }

    private:
        Cvar(class CvarInternal *internalCvar);
        class CvarInternal *internalCvar{};

        friend class CvarSystemLocal;
    };

    class CvarSystem
    {
    public:
        virtual float GetFloat(const char *name, float defValue = 0.0f) const = 0;
        virtual int GetInteger(const char *name, int defValue = 0) const = 0;
        virtual bool GetBool(const char *name, bool defValue = false) const = 0;
        virtual const char * GetString(const char *name, const char *defValue = "") const = 0;
        virtual void SetFloat(const char *name, float value) = 0;
        virtual void SetInteger(const char *name, int value) = 0;
        virtual void SetBool(const char *name, bool value) = 0;
        virtual void SetString(const char *name, const char *value) = 0;
        virtual int Num() const = 0;
        virtual Cvar GetCvar(int i) = 0;
        virtual std::vector<Cvar> GetCvars(int flags = 0, int excludeFlags = 0) = 0;
        virtual void AddFlags(int flags, int searchFlags = 0, int excludeFlags = 0) = 0;
    };

    extern CvarSystem * cvarSystem;
};


#endif //CLONE3D_CPP_CVAR_H