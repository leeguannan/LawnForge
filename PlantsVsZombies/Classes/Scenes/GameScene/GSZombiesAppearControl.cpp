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
	auto levelData = _openLevelData->readLevelData(_openLevelData->getLevelNumber());
	const auto& zombiesTypes = levelData->getZombiesType();
	const auto& probabilityTable = levelData->getZombiesTypeProbabilityFrequency();
	if (zombiesAppearFrequency >= probabilityTable.size())
	{
		return ZombiesType::None;
	}

	int number = rand() % 100;
	int sum = 0, i = -1;
	ZombiesType fallback = ZombiesType::None;
	const auto& zombiesTypeProbability = probabilityTable.at(zombiesAppearFrequency);
	for (auto& probability : zombiesTypeProbability)
	{
		++i;
		if (i >= static_cast<int>(zombiesTypes.size()))
		{
			break;
		}
		ZombiesType type = static_cast<ZombiesType>(zombiesTypes.at(i));
		if (!Zombies::isValidZombiesType(type))
		{
			continue;
		}
		if (fallback == ZombiesType::None)
		{
			fallback = type;
		}
		sum += probability;
		if (number < sum)
		{
			return type;
		}
	}
	return fallback;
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
