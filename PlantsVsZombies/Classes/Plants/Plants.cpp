/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.2.5
 *Email: 2117610943@qq.com
 */

#include "Plants.h"
#include "EmissionPlants/Bullet/Bullet.h"

#include "Zombies/Zombies.h"
#include "Scenes/GameScene/GSData.h"

int Plants::plantNumber = -1;
GLProgram* Plants::_normalGLProgram = nullptr;
GLProgram* Plants::_highLightGLProgram = nullptr;

Plants::Plants(Node* node, const Vec2& position) :
	_node(node)
,	_position(position)
,	_plantShadow(nullptr)
,	_plantImage(nullptr)
,	_plantAnimation(nullptr)
,	_soilSplashAnimation(nullptr)
,   _highLightGLProgramState(nullptr)
,	_sunNeed(NOINITIALIZATION)
,	_coolDownTime(NOINITIALIZATION)
,	_costGold(NOINITIALIZATION)
,	_costMasonry(NOINITIALIZATION)
,	_healthPoint(NOINITIALIZATION)
,	_plantTag(NOINITIALIZATION)
,	_isLoop(true)
,   _isCanDelete{ false,false }
,   _zOrder(0)
,   _highLightIntensity(0.6f)
,   _plantNumber(++plantNumber)
,   _combatEffecttiveness(0)
,   _plantsType(PlantsType::None)
,	_global(Global::getInstance())
{
}

Plants::~Plants()
{
}

SkeletonAnimation* Plants::plantInit(const std::string& plantname, const std::string& animaionname)
{
	auto iter = _global->userInformation->getAnimationData().find(plantname);
	if (iter != _global->userInformation->getAnimationData().end())/* 如果可以找到 */
	{
		_plantAnimation = SkeletonAnimation::createWithData(iter->second);
		_plantAnimation->setPosition(_position);
		_plantAnimation->setAnimation(0, animaionname, _isLoop);
		_plantAnimation->setLocalZOrder(_zOrder);
		_plantAnimation->setTag(_plantTag);
		_plantAnimation->setTimeScale(0.7f + rand() % 4 / 10.f);
		setPlantGLProgram();
		return _plantAnimation;
	}
	return nullptr;
}

void Plants::imageInit(const std::string& name, const Vec2& position)
{
	/* 与卡片贴图一致：内部贴图名缺失时回退到去掉 _2 后缀的帧名（SunFlower_2 -> SunFlower） */
	std::string frameName = name + ".png";
	if (SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName) == nullptr
		&& name.size() > 2 && name.compare(name.size() - 2, 2, "_2") == 0)
	{
		std::string fallbackName = name.substr(0, name.size() - 2) + ".png";
		if (SpriteFrameCache::getInstance()->getSpriteFrameByName(fallbackName) != nullptr)
		{
			CCLOG("Plants::imageInit: frame '%s' not found, fallback to '%s'", frameName.c_str(), fallbackName.c_str());
			frameName = fallbackName;
		}
	}
	_plantImage = Sprite::createWithSpriteFrameName(frameName);
	_plantImage->setPosition(position);
	_plantImage->setName("Preview");
	_plantImage->setOpacity(150);
	_node->addChild(_plantImage, 99);
}

void Plants::determineRelativePositionPlantsAndZombies()
{
	for (auto zombie : ZombiesGroup)
	{
		zombieEatPlant(zombie);      /* 僵尸吃植物 */

		zombieRecoveryMove(zombie);  /* 僵尸恢复移动 */
	}
}

void Plants::stopPlantsAllAction()
{
	for (auto& sunFlower : PlantsGroup)
	{
		sunFlower.second->getPlantAnimation()->stopAllActions();
	}
}

void Plants::setPlantSoilSplashAnimation(const float& scale)
{
	/* 创建种植泥土飞溅动画 */
	auto iter = _global->userInformation->getAnimationData().find("SplashOfSoil");
	if (iter != _global->userInformation->getAnimationData().end())
	{
		_soilSplashAnimation = SkeletonAnimation::createWithData(iter->second);
		_soilSplashAnimation->setPosition(Vec2(0, -50));
		_soilSplashAnimation->setAnimation(0, "SplashOfSoil", false);
		_soilSplashAnimation->setScale(scale);
		_soilSplashAnimation->setName("SplashOfSoil");
		_soilSplashAnimation->setGlobalZOrder(_plantAnimation->getGlobalZOrder());
		_plantAnimation->addChild(_soilSplashAnimation);
	}
}

void Plants::setPlantShadow(const float& scale)
{
	/* 创建植物影子 */
	_plantShadow = Sprite::createWithSpriteFrameName("plantshadow.png");
	_plantShadow->setScale(scale);
	_plantShadow->setPosition(Vec2(-5, 15));
	_plantShadow->setName("plantshadow");
	_plantAnimation->addChild(_plantShadow, -1);
}

void Plants::setPlantHurtBlink()
{
	auto action = Repeat::create(Sequence::create(
		CallFunc::create([this]()
			{
				_highLightIntensity -= 0.01f;
				_highLightGLProgramState->setUniformFloat("intensity", _highLightIntensity);
			}), DelayTime::create(0.005f), nullptr), 50);

	_plantAnimation->runAction(Sequence::create(
		CallFunc::create([this]()
			{
				_plantAnimation->setGLProgram(_highLightGLProgram);
				_highLightGLProgramState = _plantAnimation->getGLProgramState();
				_highLightGLProgramState->setUniformFloat("intensity", 0.6f);
			}), DelayTime::create(0.15f),
		CallFunc::create([this]()
			{
				_plantAnimation->setGLProgram(_normalGLProgram);
				_highLightIntensity = 0.6f;
			}), nullptr));
}

void Plants::setPlantHurtBlink(PlantsType type) const
{
	_plantAnimation->runAction(Sequence::create(TintTo::create(0.15f, Color3B(70, 70, 70)), TintTo::create(0.15f, Color3B::WHITE), nullptr));
}

void Plants::setPlantVisible(const bool visible)
{
	_plantAnimation->setVisible(visible);
}

void Plants::setPlantScale()
{
	_plantAnimation->setScale(_plantAnimation->getScale() + (4 - _plantTag / 10) / 20.f);
}

bool Plants::getPlantIsSurvive() const
{
	if (_healthPoint > 0 && _plantAnimation->isVisible())
		return true;
	return false;
}

bool Plants::getPlantVisible()
{
	return _plantAnimation->isVisible();
}

bool* Plants::getPlantIsCanDelete()
{
	return _isCanDelete;
}

bool Plants::getZombieIsTheFrontOfPlant(Zombies* zombie) const
{
	return zombie->getZombiePositionX() >= _plantAnimation->getPositionX() ? true : false;
}

bool Plants::getZombieIsSameLineWithPlant(Zombies* zombie) const
{
	return fabs(zombie->getZombiePositionY() - 10 - _plantAnimation->getPositionY()) <= 10 ? true : false;
}

bool Plants::getzombieIsEncounterPlant(Zombies* zombie) const
{
	return fabs(zombie->getZombiePositionX() - _plantAnimation->getPositionX()) <= 80 ? true : false;
}

bool Plants::playZombieEatAnimation(Zombies* zombie)
{
	auto animation = zombie->getZombieAnimation();
	if (!animation) return false;

	const string requested = zombie->getZombieEatAnimationName();
	if (animation->findAnimation(requested))
	{
		animation->setAnimation(1, requested, true);
		return true;
	}

	CCLOG("[Zombies][Warning] zombie type %d has no eat animation '%s'", static_cast<int>(zombie->getZombieType()), requested.c_str());
	const string fallbacks[] = { "Zombies_Attack", "Zombies_Eat", "Zombies_Eat1" };
	for (const auto& fallback : fallbacks)
	{
		if (animation->findAnimation(fallback))
		{
			CCLOG("[Zombies][Warning] zombie type %d falls back to '%s' for eating", static_cast<int>(zombie->getZombieType()), fallback.c_str());
			animation->setAnimation(1, fallback, true);
			return true;
		}
	}
	CCLOG("[Zombies][ERROR] zombie type %d has no usable eat/attack animation", static_cast<int>(zombie->getZombieType()));
	return false;
}

bool Plants::restoreZombieWalkAnimation(Zombies* zombie)
{
	auto animation = zombie->getZombieAnimation();
	if (!animation) return false;

	const string eatAnimation = zombie->getZombieEatAnimationName();
	const string walkAnimation = zombie->getZombieWalkAnimationName();
	if (!animation->findAnimation(eatAnimation) || !animation->findAnimation(walkAnimation))
	{
		CCLOG("[Zombies][Warning] zombie type %d cannot restore walk: eat='%s' walk='%s'",
			static_cast<int>(zombie->getZombieType()), eatAnimation.c_str(), walkAnimation.c_str());
		return false;
	}
	animation->setMix(eatAnimation, walkAnimation, 1.5f);
	animation->addAnimation(1, walkAnimation, true);
	return true;
}

void Plants::zombieEatPlant(Zombies* zombie)
{
	if (getPlantIsSurvive() && getZombieIsSameLineWithPlant(zombie) && getzombieIsEncounterPlant(zombie) && /* 植物存活 && 植物与僵尸在同一行 && 僵尸遇到植物 */
		!zombie->isSpecialImmune() && zombie->getZombieIsEatPlants()) /* 僵尸不是特殊免疫类型且会啃食植物（如气球僵尸不啃食） */
	{
		if (zombie->getZombieIsSurvive() && !zombie->getZombieIsEat())
		{
			/* 僵尸遭遇植物钩子：仅在同行接触且存活时触发，子类可自行接管本次交互（撑杆跳/冲刺等），默认返回 false 走原啃食逻辑 */
			if (zombie->onEncounterPlant(this)) return;

			/* 普通僵尸使用 Eat/Eat1；巨人使用实际存在的 Zombies_Attack。 */
			if (!playZombieEatAnimation(zombie)) return;

			const string eateffect[3] = { "chomp","chomp2","chompsoft" };
			zombie->setZombieEatPlantNumber(_plantNumber);
			zombie->setZombieStop();
			zombie->setZombieIsEat(true);
			zombie->getZombieAnimation()->setEventListener([this, eateffect](spTrackEntry* entry, spEvent* event)
				{
					const bool eatEvent = !strcmp(event->data->name, "eat") && event->intValue == 1;
					const bool attackEvent = !strcmp(event->data->name, "attack");
					if (eatEvent || attackEvent)
					{
						reducePlantHealthPoint(100);
						Bullet::playSoundEffect(eateffect[rand() % 3]);
						setPlantHurtBlink();
					}
				});
		}
	}
}

void Plants::zombieRecoveryMove(Zombies* zombie)
{
	if (!getPlantIsSurvive() && zombie->getZombieEatPlantNumber() == _plantNumber &&  /* 植物死亡 && 僵尸是吃的该植物 */
		zombie->getZombieIsEat() && zombie->getZombieIsStop()) /* 僵尸正在吃植物 && 僵尸正在停止移动 */
	{
		setPlantVisible(false);
		_plantAnimation->stopAllActions();
		Bullet::playSoundEffect("gulp");
		zombie->setZombieIsEat(false);
		if (!zombie->getZombieIsPlayDieAnimation()) /* 僵尸没有播放死亡动画 */
		{
			if (restoreZombieWalkAnimation(zombie))
			{
				zombie->setZombieCurrentSpeed(zombie->getZombieSpeed());
			}
		}
	}
}

void Plants::setPlantGLProgram()
{
	if (!_normalGLProgram || !_highLightGLProgram)
	{
		_normalGLProgram = _plantAnimation->getGLProgram();
		_highLightGLProgram = Zombies::getHighLight();
	}
}
