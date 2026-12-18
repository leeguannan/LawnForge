/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.2.4
 *Email: 2117610943@qq.com
 */
#include <random>

#include "GSAnimationLayer.h"
#include "GSDefine.h"
#include "GSData.h"
#include "GSControlLayer.h"
#include "GSButtonLayer.h"
#include "GSZombiesAppearControl.h"
#include "Based/ZombieTypeCompat.h"

#include "Plants/Plants-Files.h"
#include "Zombies/Zombies-Files.h"
#include "Plants/EmissionPlants/Bullet/Bullet.h"

#include "Based/Car.h"
#include "Based/Coin.h"
#include "Based/PlayMusic.h"

GSAnimationLayer::GSAnimationLayer(Node* node) :
	_gameScene(node)
,	_global(Global::getInstance())
,   _openLevelData(OpenLevelData::getInstance())
,   _randomSuns(nullptr)
,   _sunLayer(nullptr)
{
	_random.seed(_device());
}

GSAnimationLayer::~GSAnimationLayer()
{
	if (_randomSuns)delete _randomSuns;
}

GSAnimationLayer* GSAnimationLayer::create(Node* node)
{
	GSAnimationLayer* object = new (std::nothrow) GSAnimationLayer(node);
	if (object && object->init())
	{
		object->autorelease();
		return object;
	}
	CC_SAFE_DELETE(object);
	return nullptr;
}

void GSAnimationLayer::stopRandomSun()
{
	_sunLayer->stopAllActions();
}

bool GSAnimationLayer::init()
{
	if(!Layer::init())return false;

	createSunLayer();
	createRandomSuns();
	showCars();

	schedule([&](float delta) { gameMainLoop(delta); }, "gameMainLoop");
	schedule([&](float) {sunsDeleteUpdate(); coinDeleteUpdate(); }, 2.0f, "sunDeleteUpdate");
	
	return true;
}

void GSAnimationLayer::plantPlants()
{
	PlayMusic::playMusic(rand() % 2 == 0 ? "plant2" : "plant");

	auto plants = createDifferentPlants(buttonLayerInformation->mouseSelectImage->selectPlantsId);
	plants->setPlantPosition(ROW_COLUMN_TO_POSITION(controlLayerInformation->_plantsPosition));
	plants->setPlantLocalZOrder(SET_ANIMATION_Z_ORDER(controlLayerInformation->_plantsPosition));
	plants->setPlantRowAndColumn(controlLayerInformation->_plantsPosition);
	plants->setPlantTag(SET_TAG(controlLayerInformation->_plantsPosition));
	plants->createPlantAnimation();

	PlantsGroup.insert(pair<int, Plants*>(SET_TAG(controlLayerInformation->_plantsPosition), plants));
	CCLOG("[Battle] plant planted: type=%d col=%.0f row=%.0f sunLeft=%d PlantsGroup.size=%zu", static_cast<int>(plants->getPlantType()),
		controlLayerInformation->_plantsPosition.x, controlLayerInformation->_plantsPosition.y,
		_global->userInformation->getSunNumbers(), PlantsGroup.size());
}

Plants* GSAnimationLayer::createDifferentPlants(PlantsType plantsType)
{
	Plants* plants;
	switch (plantsType)
	{
	case PlantsType::SunFlower:        plants = new SunFlower(this, _sunLayer);    break;
	case PlantsType::PeaShooter:       plants = new PeaShooter(this);              break;
    case PlantsType::WallNut:          plants = new WallNut(this);                 break;
	case PlantsType::CherryBomb:       plants = new CherryBomb(this);              break;
	case PlantsType::PotatoMine:       plants = new PotatoMine(this);              break;
	case PlantsType::CabbagePult:      plants = new CabbagePult(this);             break;
    case PlantsType::Torchwood:        plants = new Torchwood(this);               break;
	case PlantsType::Spikeweed:        plants = new Spikeweed(this);               break;
	case PlantsType::Garlic:           plants = new Garlic(this);                  break;
	case PlantsType::FirePeaShooter:   plants = new FirePeaShooter(this);          break;
	case PlantsType::Jalapeno:         plants = new Jalapeno(this);                break;
	case PlantsType::AcidLemonShooter: plants = new AcidLemonShooter(this);        break;
	case PlantsType::Citron:           plants = new Citron(this);                  break;
	default: break;
	}
	return plants;
}

void GSAnimationLayer::deletePlants()
{
	auto multimap_iter = PlantsGroup.equal_range(SET_TAG(controlLayerInformation->_plantsPosition));
	for (auto plant = multimap_iter.first; plant != multimap_iter.second; ++plant)
	{
		plant->second->setPlantHealthPoint(0);
		plant->second->setPlantVisible(false);
		plant->second->getPlantAnimation()->stopAllActions();
	}

	controlLayerInformation->_gameMapInformation->plantsMap[static_cast<int>(
		controlLayerInformation->_plantsPosition.y)][static_cast<int>(controlLayerInformation->_plantsPosition.x)] = NO_PLANTS;
}

Zombies* GSAnimationLayer::createDifferentZombies(ZombiesType zombiesType)
{
	switch (zombiesType)
	{
	case ZombiesType::CommonZombies: return new CommonZombies(this);
	case ZombiesType::CommonFlagZombies: return new CommonFlagZombies(this);
	case ZombiesType::LmpZombies: return new LmpZombies(this);
	case ZombiesType::BalloonZombies: return new BalloonZombies(this);
	case ZombiesType::ConeZombies: return new ConeZombies(this);
	case ZombiesType::ConeZombies3: return new ConeZombies3(this);
	case ZombiesType::ConeFlagZombies: return new ConeFlagZombies(this);
	case ZombiesType::DoorZombies: return new DoorZombies(this);
	case ZombiesType::NewspaperZombies: return new NewspaperZombies(this);
	case ZombiesType::ConeZombies4: return new ConeZombies4(this);
	case ZombiesType::ConeZombies2: return new ConeZombies2(this);
	case ZombiesType::WoodZombies3: return new WoodZombies3(this);
	case ZombiesType::DoorZombies2: return new DoorZombies2(this);
	case ZombiesType::WoodZombies2: return new WoodZombies2(this);
	case ZombiesType::StrongNewspaperZombies: return new StrongNewspaperZombies(this);
	case ZombiesType::WoodZombies: return new WoodZombies(this);
	case ZombiesType::DoorZombies3: return new DoorZombies3(this);
	case ZombiesType::CommonDoorZombies: return new CommonDoorZombies(this);
	case ZombiesType::CommonDoorFlagZombies: return new CommonDoorFlagZombies(this);
	case ZombiesType::BucketZombies: return new BucketZombies(this);
	case ZombiesType::BucketFlagZombies: return new BucketFlagZombies(this);
	case ZombiesType::BucketZombies2: return new BucketZombies2(this);
	case ZombiesType::BucketZombies3: return new BucketZombies3(this);
	case ZombiesType::BucketZombies4: return new BucketZombies4(this);
	case ZombiesType::BucketZombies5: return new BucketZombies5(this);
	case ZombiesType::BonesZombies2: return new BonesZombies2(this);
	case ZombiesType::DoorZombies4: return new DoorZombies4(this);
	case ZombiesType::BucketZombies6: return new BucketZombies6(this);
	case ZombiesType::ConeDoorZombies: return new ConeDoorZombies(this);
	case ZombiesType::ConeDoorFlagZombies: return new ConeDoorFlagZombies(this);
	case ZombiesType::BonesZombies: return new BonesZombies(this);
	case ZombiesType::SnowZombies: return new SnowZombies(this);
	case ZombiesType::DoorZombies5: return new DoorZombies5(this);
	case ZombiesType::BrickZombies: return new BrickZombies(this);
	case ZombiesType::BrickZombies2: return new BrickZombies2(this);
	case ZombiesType::BucketDoorZombies: return new BucketDoorZombies(this);
	case ZombiesType::BucketDoorFlagZombies: return new BucketDoorFlagZombies(this);
	case ZombiesType::Bucket4Door4Zombies: return new Bucket4Door4Zombies(this);
	case ZombiesType::NewspaperBrickZombies: return new NewspaperBrickZombies(this);
	case ZombiesType::Brick2Door3Zombies: return new Brick2Door3Zombies(this);
	case ZombiesType::BonesDoor5Zombies: return new BonesDoor5Zombies(this);
	case ZombiesType::BrickDoor5Zombies: return new BrickDoor5Zombies(this);
	case ZombiesType::GargantuarZombies: return new GargantuarZombies(this);
	default: return nullptr;
	}
}

bool GSAnimationLayer::createZombies()
{
	uniform_int_distribution<unsigned>number(0, 500);
	auto* appearControl = controlLayerInformation->_zombiesAppearControl;
	const int wave = appearControl->getZombiesAppearFrequency();
	const ZombiesType type = appearControl->createDifferentTypeZombies(wave);
	auto zombies = createDifferentZombies(type);
	if (zombies == nullptr)
	{
		CCLOG("[LevelData][ERROR] createZombies: wave %d zombie type %d (%s) could not be instantiated", wave + 1,
			static_cast<int>(type), ZombieTypeCompat::engineName(static_cast<int>(type)));
		return false;
	}
	const int row = appearControl->getEqualProbabilityForRow();
	const int spawnX = 1780 + static_cast<int>(number(_random));
	zombies->setZombiePosition(Vec2(spawnX, row));
	zombies->createZombie();
	zombies->setZombieAttributeForGameType();
	ZombiesGroup.push_back(zombies);
	Zombies::zombiesNumbersChange("++");
	CCLOG("[Battle] spawn wave=%d zombieType=%d(%s/%s) row=%d x=%d ZombiesGroup.size=%zu alive=%u", wave + 1,
		static_cast<int>(type), ZombieTypeCompat::engineName(static_cast<int>(type)), ZombieTypeCompat::engineNameChinese(static_cast<int>(type)),
		row, spawnX, ZombiesGroup.size(), Zombies::getZombiesNumbers());
	return true;
}

void GSAnimationLayer::createZombiesOnSurvival()
{
	uniform_int_distribution<unsigned>number(0, 500);
	auto zombies = createDifferentZombies(static_cast<ZombiesType>(
		controlLayerInformation->_zombiesAppearControl->createDifferentTypeZombies()));
	if (zombies == nullptr)
	{
		CCLOG("[Warning] Unsupported zombies type skipped");
		return;
	}
	zombies->setZombiePosition(Vec2(1780 + number(_random), controlLayerInformation->_zombiesAppearControl->getEqualProbabilityForRow()));
	zombies->createZombie();
	zombies->setZombieAttributeForGameType();
	ZombiesGroup.push_back(zombies);
	Zombies::zombiesNumbersChange("++");
}

Layer* GSAnimationLayer::getSunLayer() const
{
	return _sunLayer;
}

GSAnimationLayer* GSAnimationLayer::getAnimationLayer()
{
	return this;
}

void GSAnimationLayer::createSunLayer()
{
	_sunLayer = Layer::create();
	_gameScene->addChild(_sunLayer, 6, "sunLayer");
}

void GSAnimationLayer::createRandomSuns()
{
	// ? 条件......
	auto level = _global->userInformation->getCurrentPlayLevels();
	if (level != 36 && level != 50 && level != 52)
	{
		_randomSuns = new SunFlower(this, _sunLayer);
		_randomSuns->createRandomSuns();
	}
}

void GSAnimationLayer::showCars()
{
	if (!_global->userInformation->getIsReadFileData())
	{
		const int carpositions[5] = { 180,318,456,594,732 };
		for (int i = 0; i < 5; i++)
		{
			this->runAction(Sequence::create(DelayTime::create(0.5f + 0.1 * i), CallFunc::create([=]()
				{
					PlayMusic::playMusic("plastichit2");

					auto car = new Car(this);
					car->setPosition(Vec2(455, carpositions[i]));
					car->showCar();

					CarsGroup.push_back(car);
				}), nullptr));
		}
	}
}

void GSAnimationLayer::gameMainLoop(float delta)
{
	zombiesEventUpdate(delta); /* 僵尸事件更新 */
	plantsEventUpdate();       /* 植物事件更新 */
	bulletEventUpdate();       /* 子弹事件更新 */
	carsEventUpdate();         /* 小车事件更新 */
}

void GSAnimationLayer::zombiesEventUpdate(float delta)
{
	for (auto zombie = ZombiesGroup.begin(); zombie != ZombiesGroup.end();)
	{
		if ((*zombie)->getZombieIsSurvive())
		{
			(*zombie)->updateStatusEffects(delta); /* 状态效果生命周期与移速/动画同步 */
		}
		(*zombie)->setZombieMove(delta);
		(*zombie)->zombieInjuredEventUpdate();
		(*zombie)->playZombieSoundEffect();
		Zombies::judgeZombieWin(zombie);
		Zombies::zombiesDeleteUpdate(zombie);
	}
}

void GSAnimationLayer::plantsEventUpdate()
{
	for (auto plant = PlantsGroup.begin(); plant != PlantsGroup.end(); /*++plant*/)
	{
		plant->second->determineRelativePositionPlantsAndZombies();
		plant->second->checkPlantHealthPoint();

		plantsDeleteUpdate(plant);
	}
}

void GSAnimationLayer::plantsDeleteUpdate(map<int, Plants*>::iterator& plant)
{
	if (!plant->second->getPlantVisible()) /* 植物死亡 */
	{
		if (!plant->second->getPlantIsCanDelete()[0])
		{
			plant->second->getPlantIsCanDelete()[0] = true;
			GSControlLayer::setPlantMapCanPlant(plant->second->getPlantColumn(), plant->second->getPlantRow());

			auto plants = plant;
			plant->second->getPlantAnimation()->runAction(Sequence::create(DelayTime::create(4.0f),
				CallFunc::create([plants]()
					{
						plants->second->getPlantIsCanDelete()[1] = true;
					}), nullptr));
		}
		if (plant->second->getPlantIsCanDelete()[1])
		{
			plant->second->getPlantAnimation()->removeFromParent();
			delete plant->second;
			plant->second = nullptr;
			PlantsGroup.erase(plant++);
		}
		else
		{
			++plant;
		}
	}
	else
	{
		++plant;
	}
}

void GSAnimationLayer::bulletEventUpdate()
{
	for (auto bullet = BulletGroup.begin(); bullet != BulletGroup.end();)
	{
		(*bullet)->bulletAndZombiesCollision();
		
		Bullet::bulletDeleteUpdate(bullet);
	}
}

void GSAnimationLayer::sunsDeleteUpdate()
{
	for (auto sun = SunsGroup.begin(); sun != SunsGroup.end();)
	{
		Sun::deleteSun(sun);
	}
}

void GSAnimationLayer::coinDeleteUpdate()
{
	for (auto coin = CoinsGroup.begin(); coin != CoinsGroup.end();)
	{
		Coin::deleteCoin(coin);
	}
}

void GSAnimationLayer::carsEventUpdate()
{
	for (auto car = CarsGroup.begin(); car != CarsGroup.end();)
	{
		(*car)->createCarListener();
		(*car)->deleteCar(car);
	}
}
