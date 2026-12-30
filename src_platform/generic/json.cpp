#include "json.h"

#include <assert.h>
#include <fstream>
#include <sstream>
#include <vector>
#include <filesystem>

#include "cJSON/cJSON.h"

#define CSTR2CSONSTR(x) { (char *)x, strlen(x) }

#if 1
#define ASSERT_JSON_IS_NULL(x) assert (currentJson == nullptr);
#define ASSERT_JSON_NOT_NULL(x) assert (currentJson != nullptr);
#else
#define ASSERT_JSON_IS_NULL(x) if(json != NULL) { Com_Warning("JSON has opened\n"); x; };
#define ASSERT_JSON_NOT_NULL(x) if(json == NULL) { Com_Warning("JSON not open\n"); x; };
#endif

typedef char * cstring;

c3d::Json::~Json()
{
	Close();
}

bool c3d::Json::Open(const char *filePath)
{
	ASSERT_JSON_IS_NULL(return false);

	std::fstream ifs(filePath, std::ios::in);
	if (!ifs.is_open())
		return false;

	ifs.seekg(0, std::ios::end);
	auto length = ifs.tellg();
	ifs.seekg(0, std::ios::beg);

	std::vector<char> buf(length);
	ifs.read(buf.data(), length);

	json = cJSON_Parse(buf.data());
	if (json)
		currentJson = json;
	else
		printf("Parse json '%s' fail: %s\n", filePath, cJSON_GetErrorPtr());
	return json != nullptr;
}

void c3d::Json::Close()
{
	if (json)
	{
		cJSON_Delete(json);
		json = nullptr;
	}
	currentJson = nullptr;
}

bool c3d::Json::Save(const char *filePath)
{
	ASSERT_JSON_NOT_NULL(return NULL);

	std::filesystem::create_directory(std::filesystem::path{filePath}.parent_path());

	std::fstream ofs(filePath, std::ios::out);
	auto str = cJSON_Print(json);
	ofs.write(str, strlen(str));
	ofs.close();
	cJSON_free(str);

	return true;
}

JSON c3d::Json::NewObject()
{
	currentJson = cJSON_CreateObject();
	if (!json)
		json = currentJson;
	return currentJson;
}

void c3d::Json::SetCurrent(JSON j)
{
	currentJson = j ? j : json;
}

void c3d::Json::Print() const
{
	if (json)
	{
		auto str = cJSON_Print(json);
		printf("%s\n", str);
		cJSON_free(str);
	}
}

bool c3d::Json::WriteUnsignedInt(const char *name, unsigned int val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddNumberToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteInt(const char *name, int val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddNumberToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteFloat(const char *name, float val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddNumberToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteDouble(const char *name, double val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddNumberToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteBool(const char *name, bool val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddBoolToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteString(const char *name, const char *val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddStringToObject(currentJson, name, val) != nullptr;
}

bool c3d::Json::WriteVec3(const char *name, const vec3 &val)
{
	ASSERT_JSON_NOT_NULL(return false);
	std::string tmp;
	std::stringstream ss{tmp};
	ss << val[0] << " " << val[1] << " " << val[2];
	ss.flush();
	return cJSON_AddStringToObject(currentJson, name, tmp.c_str()) != nullptr;
}

bool c3d::Json::Write(const char *name, const JSON &val)
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_AddItemToObject(currentJson, name, val) == cJSON_True;
}

bool c3d::Json::ReadFloat(const char *name, float &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	JSON j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = (float)cJSON_GetNumberValue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadDouble(const char *name, double &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = cJSON_GetNumberValue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadUnsignedInt(const char *name, unsigned int &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = (unsigned int)cJSON_GetNumberValue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadInt(const char *name, int &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = (int)cJSON_GetNumberValue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadBool(const char *name, bool &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = cJSON_IsTrue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadString(const char *name, std::string &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		val = cJSON_GetStringValue(j);
		return true;
	}
	return false;
}

bool c3d::Json::ReadVec3(const char *name, vec3 &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		const char *text = cJSON_GetStringValue(j);
		if (sscanf(text, "%f %f %f", &val[0], &val[1], &val[2]) == 3)
			return true;
	}
	return false;
}

bool c3d::Json::ReadAsString(const char *name, std::string &val) const
{
	ASSERT_JSON_NOT_NULL(return false);
	auto j = cJSON_GetObjectItemCaseSensitive(currentJson, name);
	if (j)
	{
		if (cJSON_IsBool(j))
			val = cJSON_IsTrue(j) ? "true" : "false";
		else if (cJSON_IsNumber(j))
			val = std::to_string(cJSON_GetNumberValue(j));
		else if (cJSON_IsString(j))
			val = cJSON_GetStringValue(j);
		else if (cJSON_IsNull(j))
			val = "";
		else if (cJSON_IsObject(j))
			return false;
		else if (cJSON_IsArray(j))
			return false;
		return true;
	}
	else
		return false;
}

JSON c3d::Json::Read(const char *name) const
{
	ASSERT_JSON_NOT_NULL(return false);
	return cJSON_GetObjectItemCaseSensitive(currentJson, name);
}
