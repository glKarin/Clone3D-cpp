#ifndef CLONE3D_CPP_JSON_H
#define CLONE3D_CPP_JSON_H

#include <string>

typedef struct cJSON * JSON;

namespace c3d {

typedef float vec3[3];

    class Json
    {
    public:
        Json() = default;
        ~Json();

        bool Open(const char *filePath);
        bool Save(const char *filePath);
        void Close();
        JSON NewObject();
        void SetCurrent(JSON j = nullptr);
        void Print() const;

        bool ReadUnsignedInt(const char *name, unsigned int &val) const;
        bool ReadInt(const char *name, int &val) const;
        bool ReadFloat(const char *name, float &val) const;
        bool ReadDouble(const char *name, double &val) const;
        bool ReadBool(const char *name, bool &val) const;
        bool ReadString(const char *name, std::string &val) const;
        bool ReadVec3(const char *name, vec3 &val) const;
        bool ReadAsString(const char *name, std::string &val) const;
        JSON Read(const char *name) const;

        bool WriteUnsignedInt(const char *name, unsigned int val);
        bool WriteInt(const char *name, int val);
        bool WriteFloat(const char *name, float val);
        bool WriteDouble(const char *name, double val);
        bool WriteBool(const char *name, bool val);
        bool WriteString(const char *name, const char *val);
        bool WriteVec3(const char *name, const vec3 &val);
        bool Write(const char *name, const JSON &val);

    private:
        JSON json = nullptr;
        JSON currentJson = nullptr;
    };

};

#endif
