#include "Based/LevelData.h"
#include "Based/GameType.h"
#include <set>

OpenLevelData* OpenLevelData::_instance = nullptr;

namespace
{
	string joinInts(const vector<int>& values)
	{
		string result = "[";
		for (size_t i = 0; i < values.size(); ++i)
		{
			if (i > 0) result += ",";
			result += std::to_string(values[i]);
		}
		result += "]";
		return result;
	}
}

namespace
{
	bool endsWith(const string& text, const string& suffix)
	{
		return text.size() >= suffix.size()
			&& text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
	}

	bool intMemberEquals(const rapidjson::Value& object, const char* name, int expected)
	{
		auto it = object.FindMember(name);
		return it != object.MemberEnd() && it->value.IsInt() && it->value.GetInt() == expected;
	}

	bool isIntVectorEqual(const rapidjson::Value& object, const char* name, int expected)
	{
		auto it = object.FindMember(name);
		if (it == object.MemberEnd() || !it->value.IsArray()) return false;
		const rapidjson::Value& array = it->value;
		if (array.Size() != 1 || !array[0].IsInt()) return false;
		return array[0].GetInt() == expected;
	}

	/*
	 * 官方资源包 GameDataModernWorld.reanim.compiled 的 Level_1 是一个退化占位配置：
	 * 仅 1 波、1 秒后出现、1 只原始编号 43(Gargantuar)。它字段完整、JSON 合法，
	 * 因此不能靠解析错误或概率为 0 发现。同一资源包里的完整现代世界数据
	 * GameDataModernWorld2 / _0 除 Level_1 为正常的 5 波 20 只普通僵尸外，其余 51 关逐字段一致。
	 * 仅在确切的默认文件名 + 确切的退化指纹同时成立时才修复，避免误伤真正的单波关卡。
	 */
	bool isDefectiveModernWorldLevel1(const Document& doc)
	{
		if (!doc.IsObject()) return false;
		auto it = doc.FindMember("Level_1");
		if (it == doc.MemberEnd() || !it->value.IsObject()) return false;
		const rapidjson::Value& level = it->value;
		return intMemberEquals(level, "Frequency", 1)
			&& intMemberEquals(level, "FirstFrequencyTime", 1)
			&& isIntVectorEqual(level, "ZombiesType", 43)
			&& isIntVectorEqual(level, "ZombiesNumbers", 1);
	}

	bool decodeLevelDocument(const string& raw, Document& doc, string& error, string& encodingNote)
	{
		encodingNote.clear();
		if (raw.empty())
		{
			error = "file is missing or empty";
			return false;
		}
		size_t begin = 0;
		if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF
			&& static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF)
		{
			begin = 3;
		}
		size_t first = raw.find_first_not_of(" \t\r\n", begin);
		if (first != string::npos && raw[first] == '{')
		{
			encodingNote = "plain JSON, no decryption applied";
			doc.Parse<rapidjson::kParseDefaultFlags>(raw.c_str() + first);
		}
		else
		{
			if (raw.size() % 2 != 0)
			{
				error = "encrypted file has odd byte length";
				return false;
			}
			/* 密文为二进制半字节对，每次打开只解密一次，不重复解密 */
			vector<char> plain(raw.size() / 2 + 1, '\0');
			int h, l, m, n, j = 0;
			for (size_t i = 0; i < raw.size(); i += 2)
			{
				h = (raw[i] - 'x');
				l = (raw[i + 1] - 'z');
				m = (h << 4);
				n = (l & 0xf);
				plain[j++] = static_cast<char>(m + n);
			}
			encodingNote = "decrypted once: " + std::to_string(raw.size()) + " cipher bytes -> "
				+ std::to_string(raw.size() / 2) + " plain bytes, firstChar='" + (plain[0] ? string(1, plain[0]) : string("?")) + "'";
			doc.Parse<rapidjson::kParseDefaultFlags>(plain.data(), raw.size() / 2);
		}
		if (doc.HasParseError())
		{
			error = "JSON ParseError code=" + std::to_string(static_cast<int>(doc.GetParseError()))
				+ " offset=" + std::to_string(doc.GetErrorOffset());
			return false;
		}
		if (!doc.IsObject())
		{
			error = "level document root is not a JSON object";
			return false;
		}
		return true;
	}
}

OpenLevelData* OpenLevelData::getInstance()
{
	if (_instance == nullptr)
	{
		_instance = new (std::nothrow)OpenLevelData;
	}
	return _instance;
}

bool OpenLevelData::openLevelsData(const string& worlddata)
{
	documentInit();
	_worldDataFile = worlddata;
	_requestedWorldDataFile = worlddata;
	_compatibilityNote.clear();
	_lastError.clear();
	_lastOpenOk = false;
	_zombieSchema = LevelZombieSchema::Legacy14;
	_documentLevelCount = 0;

	string str = FileUtils::getInstance()->getStringFromFile(worlddata);
	CCLOG("[LevelData] openLevelsData('%s') rawBytes=%zu", worlddata.c_str(), str.size());
	if (str.empty())
	{
		_lastError = "level file '" + worlddata + "' is missing or empty";
		CCLOG("[LevelData][ERROR] %s", _lastError.c_str());
		_document->SetNull();
		return false;
	}

	/* 明文 JSON 兼容：去掉可能的 UTF-8 BOM，跳过前导空白后首字符为 '{' 时直接解析 */
	size_t begin = 0;
	if (str.size() >= 3 && static_cast<unsigned char>(str[0]) == 0xEF
		&& static_cast<unsigned char>(str[1]) == 0xBB && static_cast<unsigned char>(str[2]) == 0xBF)
	{
		begin = 3;
	}
	size_t first = str.find_first_not_of(" \t\r\n", begin);
	const bool plainJson = (first != string::npos && str[first] == '{');

	_document->SetNull();
	if (plainJson)
	{
		CCLOG("[LevelData] '%s' is plain JSON, no decryption applied", worlddata.c_str());
		_document->Parse<rapidjson::kParseDefaultFlags>(str.c_str() + first);
	}
	else
	{
		if (str.size() % 2 != 0)
		{
			_lastError = "encrypted level file has odd byte length";
			CCLOG("[LevelData][ERROR] %s (%zu bytes)", _lastError.c_str(), str.size());
			_document->SetNull();
			return false;
		}
		/* 密文为二进制半字节对，单次解密（每次打开文档只解密一次，不重复解密） */
		vector<char> plain(str.size() / 2 + 1, '\0');
		decrypt(str, plain.data());
		const size_t plainLength = str.size() / 2;
		CCLOG("[LevelData] '%s' decrypted once: %zu cipher bytes -> %zu plain bytes, firstChar='%c'",
			worlddata.c_str(), str.size(), plainLength, plain[0]);
		_document->Parse<rapidjson::kParseDefaultFlags>(plain.data(), plainLength);
	}

	if (_document->HasParseError())
	{
		const int code = static_cast<int>(_document->GetParseError());
		const size_t offset = _document->GetErrorOffset();
		_lastError = "JSON ParseError code=" + std::to_string(code) + " offset=" + std::to_string(offset);
		CCLOG("[LevelData][ERROR] '%s' %s", worlddata.c_str(), _lastError.c_str());
		_document->SetNull();
		return false;
	}
	if (!_document->IsObject())
	{
		_lastError = "level document root is not a JSON object";
		CCLOG("[LevelData][ERROR] '%s' %s", worlddata.c_str(), _lastError.c_str());
		_document->SetNull();
		return false;
	}

	/*
	 * 已知发布数据缺陷修复（仅针对官方默认现代世界常规文件的指纹）。
	 * 修复发生在进入任何关卡之前，因此 UI、进度条、刷怪和胜负判定都使用同一份完整文档。
	 */
	const string defectiveSuffix = "GameDataModernWorld.reanim.compiled";
	if (endsWith(worlddata, defectiveSuffix) && isDefectiveModernWorldLevel1(*_document))
	{
		const string companion = worlddata.substr(0, worlddata.size() - defectiveSuffix.size())
			+ "GameDataModernWorld2.reanim.compiled";
		CCLOG("[LevelData][COMPAT] '%s' Level_1 is the shipped degenerate placeholder (Frequency=1, FirstFrequencyTime=1, ZombiesType=[43], ZombiesNumbers=[1]); trying complete companion '%s'",
			worlddata.c_str(), companion.c_str());
		const string candidateRaw = FileUtils::getInstance()->getStringFromFile(companion);
		Document candidate;
		string candidateError, candidateEncoding;
		if (decodeLevelDocument(candidateRaw, candidate, candidateError, candidateEncoding))
		{
			auto level1 = candidate.FindMember("Level_1");
			const bool companionLooksComplete = level1 != candidate.MemberEnd() && level1->value.IsObject()
				&& level1->value.HasMember("Frequency") && level1->value["Frequency"].IsInt()
				&& level1->value["Frequency"].GetInt() > 1
				&& level1->value.HasMember("ZombiesNumbers") && level1->value["ZombiesNumbers"].IsArray()
				&& level1->value["ZombiesNumbers"].Size() >= static_cast<size_t>(level1->value["Frequency"].GetInt());
			if (companionLooksComplete)
			{
				const string previous = worlddata + " (Level_1 defect)";
				_document->Swap(candidate);
				_worldDataFile = companion;
				_compatibilityNote = "Level_1 placeholder in " + previous + " replaced by complete companion dataset " + companion;
				CCLOG("[LevelData][COMPAT] repaired: effectiveFile='%s' (%s); %s", companion.c_str(), candidateEncoding.c_str(), _compatibilityNote.c_str());
			}
			else
			{
				candidateError = "companion has no complete Level_1";
			}
		}
		if (_compatibilityNote.empty())
		{
			_lastError = "Level_1 is a known degenerate shipped placeholder and repair dataset '" + companion + "' is unusable: " + candidateError;
			CCLOG("[LevelData][ERROR] %s", _lastError.c_str());
			_document->SetNull();
			return false;
		}
	}

	/* 探测编号体系并输出文档概览 */
	vector<int> allRawTypes;
	set<int> distinctTypes;
	int levelCount = 0;
	for (auto it = _document->MemberBegin(); it != _document->MemberEnd(); ++it)
	{
		if (!it->name.IsString()) continue;
		const string name(it->name.GetString(), it->name.GetStringLength());
		if (name.compare(0, 6, "Level_") != 0 || !it->value.IsObject()) continue;
		++levelCount;
		if (!it->value.HasMember("ZombiesType") || !it->value["ZombiesType"].IsArray()) continue;
		const auto& types = it->value["ZombiesType"];
		for (rapidjson::SizeType i = 0; i < types.Size(); ++i)
		{
			if (!types[i].IsInt()) continue;
			const int id = types[i].GetInt();
			allRawTypes.push_back(id);
			distinctTypes.insert(id);
		}
	}
	_zombieSchema = ZombieTypeCompat::detectSchema(allRawTypes);
	_lastOpenOk = true;
	_documentLevelCount = static_cast<size_t>(levelCount);
	CCLOG("[LevelData] '%s' parsed OK: levels=%d schema=%s distinctRawTypes=%zu maxRawType=%d",
		_worldDataFile.c_str(), levelCount, ZombieTypeCompat::schemaName(_zombieSchema), distinctTypes.size(),
		distinctTypes.empty() ? 0 : *distinctTypes.rbegin());
	return true;
}

void OpenLevelData::decrypt(char* cSrc, char* cDest) 
{
	int   i, h, l, m, n, j = 0;
	int len = strlen(cSrc);
	for (i = 0; i < len; i = i + 2)
	{
		h = (cSrc[i] - 'x');
		l = (cSrc[i + 1] - 'z');
		m = (h << 4);
		n = (l & 0xf);
		cDest[j] = m + n;
		j++;
	}
	cDest[j] = '\0';
}

void OpenLevelData::decrypt(string& cSrc, char* cDest)
{
	int   i, h, l, m, n, j = 0;
	for (i = 0; i < static_cast<int>(cSrc.size()); i = i + 2)
	{
		h = (cSrc[i] - 'x');
		l = (cSrc[i + 1] - 'z');
		m = (h << 4);
		n = (l & 0xf);
		cDest[j] = m + n;
		j++;
	}
	cDest[j] = '\0';
}

Document* OpenLevelData::getDocument()
{
	return _document;
}

void OpenLevelData::createLevelData(const int level, const char* levelName)
{
	/* map中如果没有关卡数据 */
	if (!_levelData.count(level))
	{
		LevelData* levelData = new LevelData;
		levelData->readLevelData(levelName);
		_levelData.insert(pair<int, LevelData*>(level, levelData));
	}
}

LevelData* OpenLevelData::readLevelData(const int level)
{
	auto data = _levelData.find(level);
	if (data != _levelData.end())
	{
		return data->second;
	}
	return nullptr;
}

void OpenLevelData::setLevelNumber(const int levelNumber)
{
	_levelNumber = levelNumber;
}

int OpenLevelData::getLevelNumber() const
{
	return _levelNumber;
}

void OpenLevelData::documentInit()
{
	for (auto data : _levelData)
	{
		delete data.second; 
		data.second = nullptr;
	}
	_levelData.clear();
}

LevelData::LevelData():
	_isEncryption(false),
	_zombiesIsVisible(false),
	_zombiesIsSmall(false),
	_zombiesIsBig(false),
	_isNoPlants(false),
	_zombiesFrequency(0),
	_coinNumbers(0),
	_atLeastSunNumbers(-1),
	_flowerPosition(-1),
	_carNumbers(0),
	_usePlantsNumbers(666666),
	_firstFrequencyTime(18),
	_userLose(0),
	_document(nullptr),
	_zombieSchema(LevelZombieSchema::Legacy14),
	_parsed(false)
{
}

LevelData::~LevelData()
{
}

void LevelData::reset()
{
	_isEncryption = false;
	_zombiesIsVisible = false;
	_zombiesIsSmall = false;
	_zombiesIsBig = false;
	_isNoPlants = false;
	_zombiesFrequency = 0;
	_coinNumbers = 0;
	_atLeastSunNumbers = -1;
	_flowerPosition = -1;
	_carNumbers = 0;
	_usePlantsNumbers = 666666;
	_firstFrequencyTime = 18;
	_userLose = 0;
	_gameType.clear();
	_zombiesType.clear();
	_rawZombiesType.clear();
	_zombiesNumbers.clear();
	_munchZombiesFrequency.clear();
	_zombiesTypeProbabilityFrequency.clear();
	_noPlantsPosition.clear();
	_document = nullptr;
	_zombieSchema = LevelZombieSchema::Legacy14;
	_levelName.clear();
	_parsed = false;
	_validationErrors.clear();
}

void LevelData::appendValidationError(const string& text)
{
	_validationErrors.push_back(text);
}

bool LevelData::readLevelData(const char* LevelName)
{
	reset();
	_levelName = (LevelName != nullptr) ? LevelName : "";
	OpenLevelData* openData = OpenLevelData::getInstance();
	_document = openData->getDocument();
	_zombieSchema = openData->getZombieSchema();

	if (_document == nullptr || !_document->IsObject())
	{
		appendValidationError("level document is missing or not a JSON object (file '" + openData->getWorldDataFile() + "')");
		CCLOG("[LevelData][ERROR] %s: %s", _levelName.c_str(), _validationErrors.back().c_str());
		return false;
	}
	if (LevelName == nullptr || !_document->HasMember(LevelName))
	{
		appendValidationError("level '" + _levelName + "' not found in '" + openData->getWorldDataFile() + "'");
		CCLOG("[LevelData][ERROR] %s", _validationErrors.back().c_str());
		return false;
	}
	const rapidjson::Value& root = (*_document)[LevelName];
	if (!root.IsObject())
	{
		appendValidationError("level '" + _levelName + "' is not a JSON object");
		CCLOG("[LevelData][ERROR] %s", _validationErrors.back().c_str());
		return false;
	}

	/* 严格类型读取：字段缺失或类型不符记为结构错误，而不是触发 rapidjson 断言 */
	auto readBool = [&](const char* key, bool& out)
	{
		if (!root.HasMember(key) || !root[key].IsBool())
		{
			appendValidationError(string("field '") + key + "' is missing or not a boolean");
			return;
		}
		out = root[key].GetBool();
	};
	auto readInt = [&](const char* key, int& out)
	{
		if (!root.HasMember(key) || !root[key].IsInt())
		{
			appendValidationError(string("field '") + key + "' is missing or not an integer");
			return;
		}
		out = root[key].GetInt();
	};
	auto readNumber = [&](const char* key, float& out)
	{
		if (!root.HasMember(key) || !root[key].IsNumber())
		{
			appendValidationError(string("field '") + key + "' is missing or not a number");
			return;
		}
		out = root[key].GetFloat();
	};
	auto readIntArray = [&](const char* key, vector<int>& out)
	{
		if (!root.HasMember(key) || !root[key].IsArray())
		{
			appendValidationError(string("field '") + key + "' is missing or not an array");
			return;
		}
		const auto& arr = root[key];
		for (rapidjson::SizeType i = 0; i < arr.Size(); ++i)
		{
			if (!arr[i].IsInt())
			{
				appendValidationError(string("field '") + key + "'[" + std::to_string(i) + "] is not an integer");
				continue;
			}
			out.push_back(arr[i].GetInt());
		}
	};

	readBool("IsEncryption", _isEncryption);
	readInt("CoinNumbers", _coinNumbers);
	readInt("Frequency", _zombiesFrequency);
	readInt("FirstFrequencyTime", _firstFrequencyTime);
	readNumber("UserLose", _userLose);
	readIntArray("GameType", _gameType);
	readIntArray("ZombiesType", _rawZombiesType);
	readIntArray("MunchZombiesFrequency", _munchZombiesFrequency);
	readIntArray("ZombiesNumbers", _zombiesNumbers);

	if (!root.HasMember("ZombiesTypeProbability") || !root["ZombiesTypeProbability"].IsArray())
	{
		appendValidationError("field 'ZombiesTypeProbability' is missing or not an array");
	}
	else
	{
		const auto& table = root["ZombiesTypeProbability"];
		for (rapidjson::SizeType i = 0; i < table.Size(); ++i)
		{
			if (!table[i].IsArray())
			{
				appendValidationError("ZombiesTypeProbability[" + std::to_string(i) + "] is not an array");
				_zombiesTypeProbabilityFrequency.push_back(vector<int>());
				continue;
			}
			vector<int> row;
			for (rapidjson::SizeType j = 0; j < table[i].Size(); ++j)
			{
				if (!table[i][j].IsInt())
				{
					appendValidationError("ZombiesTypeProbability[" + std::to_string(i) + "][" + std::to_string(j) + "] is not an integer");
					continue;
				}
				row.push_back(table[i][j].GetInt());
			}
			_zombiesTypeProbabilityFrequency.push_back(row);
		}
	}

	/* 编号体系映射：原始编号 -> 旧引擎 ZombiesType 整数，保持与原始列表下标一一对应 */
	_zombiesType.clear();
	for (int rawId : _rawZombiesType)
	{
		_zombiesType.push_back(ZombieTypeCompat::toEngineType(rawId, _zombieSchema));
	}

	const bool structureOk = _validationErrors.empty();
	_parsed = structureOk;

	/* 进入关卡时的配置日志：关卡名、总波数、首波时间、僵尸种类、每波数量、概率行数、规则 */
	CCLOG("[LevelData] %s parsed: schema=%s Frequency=%d FirstFrequencyTime=%d ZombiesNumbers=%s MunchZombiesFrequency=%s GameType=%s ProbabilityRows=%zu",
		_levelName.c_str(), ZombieTypeCompat::schemaName(_zombieSchema), _zombiesFrequency, _firstFrequencyTime,
		joinInts(_zombiesNumbers).c_str(), joinInts(_munchZombiesFrequency).c_str(), joinInts(_gameType).c_str(),
		_zombiesTypeProbabilityFrequency.size());
	CCLOG("[LevelData] %s ZombiesType(raw->engine)=[%s]", _levelName.c_str(), getZombiesTypeDescription().c_str());
	for (size_t i = 0; i < _zombiesTypeProbabilityFrequency.size(); ++i)
	{
		CCLOG("[LevelData] %s wave %zu probability=%s", _levelName.c_str(), i + 1, joinInts(_zombiesTypeProbabilityFrequency[i]).c_str());
	}

	if (structureOk)
	{
		setGameTypes(LevelName);
		_parsed = _validationErrors.empty();
		validate();
	}

	if (!_validationErrors.empty())
	{
		for (const auto& error : _validationErrors)
		{
			CCLOG("[LevelData][ERROR] %s: %s", _levelName.c_str(), error.c_str());
		}
	}
	CCLOG("[LevelData] %s validation=%s", _levelName.c_str(), isPlayable() ? "PASS" : "FAIL");
	return _parsed;
}

string LevelData::getZombiesTypeDescription() const
{
	string result;
	for (size_t i = 0; i < _rawZombiesType.size(); ++i)
	{
		if (i > 0) result += ", ";
		result += ZombieTypeCompat::describe(_rawZombiesType[i], _zombieSchema);
	}
	return result;
}

void LevelData::validate()
{
	if (_zombiesFrequency <= 0)
	{
		appendValidationError("Frequency must be > 0 (got " + std::to_string(_zombiesFrequency) + ")");
	}
	if (_firstFrequencyTime < 0)
	{
		appendValidationError("FirstFrequencyTime must be >= 0 (got " + std::to_string(_firstFrequencyTime) + ")");
	}
	if (_zombiesType.empty())
	{
		appendValidationError("ZombiesType is empty");
	}
	for (size_t i = 0; i < _rawZombiesType.size() && i < _zombiesType.size(); ++i)
	{
		if (_zombiesType[i] <= 0)
		{
			appendValidationError("ZombiesType[" + std::to_string(i) + "]=" + std::to_string(_rawZombiesType[i])
				+ " (" + ZombieTypeCompat::rawName(_rawZombiesType[i], _zombieSchema)
				+ ") cannot be mapped to an instantiable engine ZombiesType");
		}
	}

	const int frequency = _zombiesFrequency > 0 ? _zombiesFrequency : 0;
	if (frequency > 0)
	{
		if (_zombiesNumbers.size() < static_cast<size_t>(frequency))
		{
			appendValidationError("ZombiesNumbers has " + std::to_string(_zombiesNumbers.size())
				+ " entries but Frequency=" + std::to_string(frequency));
		}
		for (size_t w = 0; w < _zombiesNumbers.size() && w < static_cast<size_t>(frequency); ++w)
		{
			if (_zombiesNumbers[w] <= 0)
			{
				appendValidationError("ZombiesNumbers[" + std::to_string(w) + "]=" + std::to_string(_zombiesNumbers[w]) + " must be > 0");
			}
		}
		if (_zombiesTypeProbabilityFrequency.size() < static_cast<size_t>(frequency))
		{
			appendValidationError("ZombiesTypeProbability has " + std::to_string(_zombiesTypeProbabilityFrequency.size())
				+ " rows but Frequency=" + std::to_string(frequency));
		}
		for (size_t w = 0; w < _zombiesTypeProbabilityFrequency.size() && w < static_cast<size_t>(frequency); ++w)
		{
			const vector<int>& row = _zombiesTypeProbabilityFrequency[w];
			int validSum = 0;
			for (size_t c = 0; c < row.size(); ++c)
			{
				const int probability = row[c];
				if (probability < 0)
				{
					appendValidationError("wave " + std::to_string(w + 1) + " probability column " + std::to_string(c)
						+ " is negative (" + std::to_string(probability) + ")");
					continue;
				}
				if (probability == 0) continue;
				if (c >= _rawZombiesType.size())
				{
					appendValidationError("wave " + std::to_string(w + 1) + " probability column " + std::to_string(c)
						+ "=" + std::to_string(probability) + " has no matching ZombiesType entry");
					continue;
				}
				if (_zombiesType[c] <= 0)
				{
					appendValidationError("wave " + std::to_string(w + 1) + " zombie type raw "
						+ std::to_string(_rawZombiesType[c]) + " (probability " + std::to_string(probability)
						+ ") is not instantiable");
					continue;
				}
				validSum += probability;
			}
			if (validSum <= 0)
			{
				appendValidationError("wave " + std::to_string(w + 1) + " has no valid zombie probability (sum=0)");
			}
		}
	}

	/* MunchZombiesFrequency 只影响进度条上小波旗帜的位置，越界仅告警不阻断 */
	for (int m : _munchZombiesFrequency)
	{
		if (m <= 0 || m > _zombiesFrequency)
		{
			CCLOG("[LevelData][WARNING] %s MunchZombiesFrequency entry %d is outside 1..%d", _levelName.c_str(), m, _zombiesFrequency);
		}
	}
}

void LevelData::setGameTypes(const char* LevelName)
{
	const rapidjson::Value& root = (*_document)[LevelName];
	for (unsigned int i = 0; i < _gameType.size(); i++)
	{
		switch (static_cast<GameTypes>(_gameType.at(i)))
		{
		case GameTypes::AtLeastSunNumbers:
			if (root.HasMember("AtLeastSunNumbers") && root["AtLeastSunNumbers"].IsInt())
				_atLeastSunNumbers = root["AtLeastSunNumbers"].GetInt();
			else
				appendValidationError("GameType AtLeastSunNumbers requires integer field 'AtLeastSunNumbers'");
			break;
		case GameTypes::FlowerPosition:
			if (root.HasMember("FlowerPosition") && root["FlowerPosition"].IsInt())
				_flowerPosition = 570 + 122 * root["FlowerPosition"].GetInt();
			else
				appendValidationError("GameType FlowerPosition requires integer field 'FlowerPosition'");
			break;
		case GameTypes::CarNumbers:
			if (root.HasMember("CarNumbers") && root["CarNumbers"].IsInt())
				_carNumbers = root["CarNumbers"].GetInt();
			else
				appendValidationError("GameType CarNumbers requires integer field 'CarNumbers'");
			break;
		case GameTypes::UserPlantsNumbers:
			if (root.HasMember("UserPlantsNumbers") && root["UserPlantsNumbers"].IsInt())
				_usePlantsNumbers = root["UserPlantsNumbers"].GetInt();
			else
				appendValidationError("GameType UserPlantsNumbers requires integer field 'UserPlantsNumbers'");
			break;
		case GameTypes::ZombiesInvisible:
			_zombiesIsVisible = true;
			break;
		case GameTypes::SmallZombies:
			_zombiesIsSmall = true;
			break;
		case GameTypes::BigZombies:
			_zombiesIsBig = true;
			break;
		case GameTypes::NoPlants:
		{
			_isNoPlants = true;
			if (!root.HasMember("NoPlants") || !root["NoPlants"].IsArray())
			{
				appendValidationError("GameType NoPlants requires array field 'NoPlants'");
				break;
			}
			const auto& noPlants = root["NoPlants"];
			for (rapidjson::SizeType k = 0; k < noPlants.Size(); ++k)
			{
				if (!noPlants[k].IsArray() || noPlants[k].Size() < 2 || !noPlants[k][0].IsInt() || !noPlants[k][1].IsInt())
				{
					appendValidationError("NoPlants[" + std::to_string(k) + "] must be an integer pair [x, y]");
					continue;
				}
				MyPoint point;
				point.x = noPlants[k][0].GetInt();
				point.y = noPlants[k][1].GetInt();
				_noPlantsPosition.push_back(point);
			}
		}
		break;
		default:
			break;
		}
	}
}
