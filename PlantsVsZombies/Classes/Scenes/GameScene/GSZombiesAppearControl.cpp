/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.1.28
 *Email: 2117610943@qq.com
 */

#include "GSZombiesAppearControl.h"

ZombiesAppearControl::ZombiesAppearControl() :
  _zombiesAppearFrequency(0)
, _lastFrequencyZombiesWasDeath(false)
, _isBegin(false)
, _isShowWords(false)
, _time(0)
, _openLevelData(OpenLevelData::getInstance())
{
	_random.seed(time(nullptr));
}

ZombiesAppearControl::~ZombiesAppearControl()
{
}

ZombiesType ZombiesAppearControl::createDifferentTypeZombies(const unsigned int& zombiesAppearFrequency)
{
	const int levelNumber = _openLevelData->getLevelNumber();
	auto levelData = _openLevelData->readLevelData(levelNumber);
	if (levelData == nullptr)
	{
		CCLOG("[LevelData][ERROR] createDifferentTypeZombies: level %d has no LevelData", levelNumber);
		return ZombiesType::None;
	}
	const auto& zombiesTypes = levelData->getZombiesType();          /* 已映射为引擎 ZombiesType 整数 */
	const auto& rawTypes = levelData->getRawZombiesType();
	const auto& probabilityTable = levelData->getZombiesTypeProbabilityFrequency();
	if (zombiesAppearFrequency >= probabilityTable.size())
	{
		CCLOG("[LevelData][ERROR] wave %u of %s has no probability row (rows=%zu, Frequency=%d)", zombiesAppearFrequency + 1,
			levelData->getLevelName().c_str(), probabilityTable.size(), levelData->getZombiesFrequency());
		return ZombiesType::None;
	}

	/* 只统计真正可实例化的类型所对应的概率质量，避免概率区间出现空洞导致选中非法类型 */
	const auto& zombiesTypeProbability = probabilityTable.at(zombiesAppearFrequency);
	int totalProbability = 0;
	int fallbackIndex = -1;
	for (size_t i = 0; i < zombiesTypeProbability.size(); ++i)
	{
		const int probability = zombiesTypeProbability[i];
		if (probability <= 0) continue;
		if (i >= zombiesTypes.size())
		{
			CCLOG("[LevelData][ERROR] wave %u of %s probability column %zu has no ZombiesType entry", zombiesAppearFrequency + 1,
				levelData->getLevelName().c_str(), i);
			continue;
		}
		if (!Zombies::isValidZombiesType(static_cast<ZombiesType>(zombiesTypes[i])))
		{
			CCLOG("[LevelData][ERROR] wave %u of %s raw type %d (probability %d) is not instantiable", zombiesAppearFrequency + 1,
				levelData->getLevelName().c_str(), i < rawTypes.size() ? rawTypes[i] : -1, probability);
			continue;
		}
		if (fallbackIndex < 0) fallbackIndex = static_cast<int>(i);
		totalProbability += probability;
	}
	if (totalProbability <= 0 || fallbackIndex < 0)
	{
		CCLOG("[LevelData][ERROR] wave %u of %s has no valid zombie probability (sum=0)", zombiesAppearFrequency + 1,
			levelData->getLevelName().c_str());
		return ZombiesType::None;
	}

	int number = rand() % totalProbability;
	int sum = 0;
	for (size_t i = 0; i < zombiesTypeProbability.size() && i < zombiesTypes.size(); ++i)
	{
		const int probability = zombiesTypeProbability[i];
		if (probability <= 0) continue;
		const ZombiesType type = static_cast<ZombiesType>(zombiesTypes[i]);
		if (!Zombies::isValidZombiesType(type)) continue;
		sum += probability;
		if (number < sum)
		{
			return type;
		}
	}
	return static_cast<ZombiesType>(zombiesTypes[fallbackIndex]);
}

ZombiesType ZombiesAppearControl::createDifferentTypeZombies()
{
	return ZombiesType();
}

int ZombiesAppearControl::getZombiesNumbersForAppearFrequency(const unsigned int& ZombiesAppearFrequency)
{
	const auto& zombiesNumbers = _openLevelData->readLevelData(
		_openLevelData->getLevelNumber())->getZombiesNumbers();
	if (ZombiesAppearFrequency >= zombiesNumbers.size() || zombiesNumbers.at(ZombiesAppearFrequency) <= 0)
	{
		CCLOG("[Warning] ZombiesNumbers missing for frequency %u", ZombiesAppearFrequency);
		return 0;
	}
	const unsigned int number = zombiesNumbers.at(ZombiesAppearFrequency);
	return number + rand() % number;
}

int ZombiesAppearControl::getZombiesAppearFrequency() const
{
	return _zombiesAppearFrequency;
}

bool ZombiesAppearControl::getLastFrequencyZombiesWasDeath() const
{
	return _lastFrequencyZombiesWasDeath;
}

bool ZombiesAppearControl::getIsBegin() const
{
	return _isBegin;
}

bool ZombiesAppearControl::getIsShowWords() const
{
	return _isShowWords;
}

double ZombiesAppearControl::getTime() const
{
	return _time;
}

int ZombiesAppearControl::getEqualProbabilityForRow()
{
	uniform_int_distribution<unsigned>number(0, 4);

	if (_judgeZombieRow.size() == 5)
	{
		_judgeZombieRow.clear();
	}

	unsigned int row;
	do
	{
		row = number(_random);
	} while (_judgeZombieRow.count(row));

	_judgeZombieRow.insert(row);

	return _zombiesPosition[row];
}

void ZombiesAppearControl::setZombiesAppearFrequency(const unsigned int zombiesAppearFrequency)
{
	_zombiesAppearFrequency = zombiesAppearFrequency;
}

void ZombiesAppearControl::setZombiesAppearFrequency()
{
	++_zombiesAppearFrequency;
}

void ZombiesAppearControl::setLastFrequencyZombiesWasDeath(bool lastFrequencyZombiesWasDeath)
{
	_lastFrequencyZombiesWasDeath = lastFrequencyZombiesWasDeath;
}

void ZombiesAppearControl::setTimeClear()
{
	_time = 0;
}

void ZombiesAppearControl::setTimeAdd()
{
    ++_time;
}

void ZombiesAppearControl::setTimeAdd(const double t)
{
	_time = t;
}

void ZombiesAppearControl::setIsBegin(const bool isBegin)
{
	_isBegin = isBegin;
}

void ZombiesAppearControl::setIsShowWords(const bool isShowWords)
{
	_isShowWords = isShowWords;
}
