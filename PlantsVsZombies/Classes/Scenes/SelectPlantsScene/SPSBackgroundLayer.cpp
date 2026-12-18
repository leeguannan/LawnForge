/**
 *Copyright (c) 2019 LZ.All Right Reserved
 *Author : LZ
 *Date: 2019.8.12
 *Modify: 2020.2.3
 *Email: 2117610943@qq.com
 */

#include "SPSBackgroundLayer.h"

#include "Zombies/Zombies-Files.h"
#include "Zombies/Zombies.h"
#include "Based/LevelData.h"

SPSBackgroundLayer::SPSBackgroundLayer() :
	_global(Global::getInstance()),
	_openLevelData(OpenLevelData::getInstance()),
	_previewZombiesTag(0)
{
	_random.seed(_device());
}

SPSBackgroundLayer::~SPSBackgroundLayer()
{
}

bool SPSBackgroundLayer::init()
{
	if (!Layer::init()) return false;

	/* 创建背景 */
	createBackGroundEffect();

	setBackgroundImagePosition();

	/* 创建预览僵尸 */
	createPreviewZombie();

	return true;
}

void SPSBackgroundLayer::createBackGroundEffect()
{
	switch (_global->userInformation->getSelectWorldName())
	{
	case WorldName::Mordern:
		createMordernBackgroundImage();
		break;
	case WorldName::DarkAges:
		createFireEffect(_global->userInformation->getBackground());
		break;
	case WorldName::NeonMixtapeTour:
		break;
	case WorldName::FrostibiteCaves:
		break;
	default:
		break;
	}
}

void SPSBackgroundLayer::createMordernBackgroundImage()
{
	switch (_global->userInformation->getCurrentPlayLevels())
	{
	case 35:
	{
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background6.png"));
		auto snow = ParticleSnow::create();
		_global->userInformation->getBackground()->addChild(snow);
	}
		break;
	case 36:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background1.png"));
		break;
	case 37:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background4.png"));
		break;
	case 50:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background5.png"));
		break;
	case 51:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background3.png"));
		break;
	case 52:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background2.png"));
		break;
	default:
		_global->userInformation->setBackground(Sprite::createWithSpriteFrameName("background.png"));
		break;
	}
}

void SPSBackgroundLayer::createFireEffect(Sprite* name)
{
	auto fire = ParticleFire::create();
	fire->setPosition(Vec2(1900, 30));
	name->addChild(fire);

	auto fire1 = ParticleFire::create();
	fire1->setPosition(Vec2(1820, 1000));
	name->addChild(fire1);
}

void SPSBackgroundLayer::createPreviewZombie()
{
	srand(time(nullptr));
	switch (_global->userInformation->getSelectWorldName())
	{
	case WorldName::Mordern:
		createMordernPreviewZombies();
		break;
	case WorldName::DarkAges:
		break;
	case WorldName::NeonMixtapeTour:
		break;
	case WorldName::FrostibiteCaves:
		break;
	default:
		break;
	}

	sortZombiesPosition();
}

void SPSBackgroundLayer::createMordernPreviewZombies()
{
	uniform_int_distribution<unsigned>n(0, 2);
	uniform_int_distribution<unsigned>n1(0, 550);
	uniform_int_distribution<unsigned>n2(0, 650);
	int number = _openLevelData->readLevelData(_openLevelData->getLevelNumber())->getZombiesType().size();
	for (int i = 0; i < number; ++i)
	{
		int k;
		_previewZombies.size() < 15 ? k = n(_random) + 1 : k = 1;
		for (int j = 0; j < k; ++j)
		{
			auto zombies = createDifferentZombies(i);
			if (zombies == nullptr)
			{
				continue;
			}
			zombies->setZombiePosition(getPreviewZombiesPosition(n1, n2));
			zombies->setZombieTag(_previewZombiesTag++);
			zombies->createPreviewZombie();
			zombies->setZombieAttributeForGameType();

			PreviewZombies previewzombies;
			previewzombies.animation = zombies->getZombieAnimation();
			previewzombies.position_y = previewzombies.animation->getPositionY();
			previewzombies.position_x = previewzombies.animation->getPositionX();
			_previewZombies.push_back(previewzombies);
		}
	}
}

void SPSBackgroundLayer::setBackgroundImagePosition()
{
	if (_global->userInformation->getBackground() != nullptr)
	{
		_global->userInformation->getBackground()->setAnchorPoint(Point(0, 0));
		_global->userInformation->getBackground()->setContentSize(Size(2930, 1081));
		this->addChild(_global->userInformation->getBackground(), 0, "previewBackgroundImage");
	}
}

void SPSBackgroundLayer::sortZombiesPosition()
{
	std::sort(_previewZombies.begin(), _previewZombies.end(), cmp);

	int i = 0;
	for (auto& pre : _previewZombies)
	{
		pre.animation->setLocalZOrder(110 + i++);
		pre.animation->setOpacity(255);
		pre.animation->getChildByName("shadow")->setOpacity(255);
	}
}

Vec2 SPSBackgroundLayer::getPreviewZombiesPosition(UID& n1, UID& n2)
{
	Vec2 vec2;
	bool can;
	int x, y;
	do
	{
		can = false;
		x = 2050 + n1(_random);
		y = n2(_random) + 80;
		for (auto p : _previewZombies)
		{
			if (sqrt(pow(p.position_x - x, 2) + pow(p.position_y - y, 2)) < 100)
			{
				can = true;
				break;
			}
		}
	} while (can);

	vec2.x = x;
	vec2.y = y;

	return vec2;
}

bool SPSBackgroundLayer::cmp(PreviewZombies& a, PreviewZombies& b)
{
	return a.position_y > b.position_y;
}

Zombies* SPSBackgroundLayer::createDifferentZombies(const int& id)
{
	const auto types = _openLevelData->readLevelData(_openLevelData->getLevelNumber())->getZombiesType();
	if (id < 0 || static_cast<size_t>(id) >= types.size()) return nullptr;
	switch (static_cast<ZombiesType>(types.at(id)))
	{
	case ZombiesType::CommonZombies: return CommonZombies::create(this);
	case ZombiesType::CommonFlagZombies: return CommonFlagZombies::create(this);
	case ZombiesType::LmpZombies: return LmpZombies::create(this);
	case ZombiesType::BalloonZombies: return BalloonZombies::create(this);
	case ZombiesType::ConeZombies: return ConeZombies::create(this);
	case ZombiesType::ConeZombies3: return ConeZombies3::create(this);
	case ZombiesType::ConeFlagZombies: return ConeFlagZombies::create(this);
	case ZombiesType::DoorZombies: return DoorZombies::create(this);
	case ZombiesType::NewspaperZombies: return NewspaperZombies::create(this);
	case ZombiesType::ConeZombies4: return ConeZombies4::create(this);
	case ZombiesType::ConeZombies2: return ConeZombies2::create(this);
	case ZombiesType::WoodZombies3: return WoodZombies3::create(this);
	case ZombiesType::DoorZombies2: return DoorZombies2::create(this);
	case ZombiesType::WoodZombies2: return WoodZombies2::create(this);
	case ZombiesType::StrongNewspaperZombies: return StrongNewspaperZombies::create(this);
	case ZombiesType::WoodZombies: return WoodZombies::create(this);
	case ZombiesType::DoorZombies3: return DoorZombies3::create(this);
	case ZombiesType::CommonDoorZombies: return CommonDoorZombies::create(this);
	case ZombiesType::CommonDoorFlagZombies: return CommonDoorFlagZombies::create(this);
	case ZombiesType::BucketZombies: return BucketZombies::create(this);
	case ZombiesType::BucketFlagZombies: return BucketFlagZombies::create(this);
	case ZombiesType::BucketZombies2: return BucketZombies2::create(this);
	case ZombiesType::BucketZombies3: return BucketZombies3::create(this);
	case ZombiesType::BucketZombies4: return BucketZombies4::create(this);
	case ZombiesType::BucketZombies5: return BucketZombies5::create(this);
	case ZombiesType::BonesZombies2: return BonesZombies2::create(this);
	case ZombiesType::DoorZombies4: return DoorZombies4::create(this);
	case ZombiesType::BucketZombies6: return BucketZombies6::create(this);
	case ZombiesType::ConeDoorZombies: return ConeDoorZombies::create(this);
	case ZombiesType::ConeDoorFlagZombies: return ConeDoorFlagZombies::create(this);
	case ZombiesType::BonesZombies: return BonesZombies::create(this);
	case ZombiesType::SnowZombies: return SnowZombies::create(this);
	case ZombiesType::DoorZombies5: return DoorZombies5::create(this);
	case ZombiesType::BrickZombies: return BrickZombies::create(this);
	case ZombiesType::BrickZombies2: return BrickZombies2::create(this);
	case ZombiesType::BucketDoorZombies: return BucketDoorZombies::create(this);
	case ZombiesType::BucketDoorFlagZombies: return BucketDoorFlagZombies::create(this);
	case ZombiesType::Bucket4Door4Zombies: return Bucket4Door4Zombies::create(this);
	case ZombiesType::NewspaperBrickZombies: return NewspaperBrickZombies::create(this);
	case ZombiesType::Brick2Door3Zombies: return Brick2Door3Zombies::create(this);
	case ZombiesType::BonesDoor5Zombies: return BonesDoor5Zombies::create(this);
	case ZombiesType::BrickDoor5Zombies: return BrickDoor5Zombies::create(this);
	case ZombiesType::GargantuarZombies: return GargantuarZombies::create(this);
	default: return nullptr;
	}
}
