/**
 *Copyright (c) 2019 LZ.All Right Reserved
 *Author : LZ
 *Date: 2019.7.15
 *Emal: 2117610943@qq.com
 */

#include "LoadingScene.h"
#include "tinyxml2/tinyxml2.h"
#include "Based/LevelData.h"
#include "Based/UserInformation.h"
#include "Based/PlayMusic.h"
#include "AudioEngine.h"
#if CC_TARGET_PLATFORM != CC_PLATFORM_WIN32
#include "glfw3.h"
#endif

#define MYDEBUG 1

LoadingScene::LoadingScene() :
	_loadFileNumbers(0),
	_textNumbers(0),
	_allFileNumbers(0),
	_loadingPrecent(0),
	_label(nullptr),
	_loadingBar(nullptr),
	_listener(nullptr),
	_global(Global::getInstance()),
	_director(Director::getInstance()),
	_files(FileUtils::getInstance()),
	_userData(UserData::getInstance())
{
	_downloader.reset(new network::Downloader());
}

LoadingScene::~LoadingScene()
{
	SpriteFrameCache::getInstance()->removeSpriteFramesFromFile("resources/images/LoadingScene/LoadingScene.plist");
}

Scene* LoadingScene::createLaodingScene()
{
	return LoadingScene::create();
}

bool LoadingScene::init()
{
	if (!Scene::init())return false;

#if MYRELEASE
#   if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
	checkEdition();          /* 检查版本 */
#   endif
#endif
	setRunFirstTime();       /* 获取第一次运行时间 */
	calculateFileNumbers();  /* 计算文件总数 */
	setSystem();             /* 设置系统参数 */
	loadUserData();          /* 加载用户信息 */
	showLoadingBackGround(); /* 展示加载界面 */

	return true;
}

void LoadingScene::setSystem()
{
	/* 设置光标 */
	_director->getOpenGLView()->setCursor("resources/images/System/cursor.png", Point::ANCHOR_TOP_LEFT);

	/* 设置图标 */
	_director->getOpenGLView()->setIcon("resources/images/System/PlantsVsZombies.png");

}

void LoadingScene::loadUserData()
{
	auto userdefault = UserDefault::getInstance();

	/* 读取用户存档名称 */
	for (int i = 0; i < 8; i++)
	{
		if (!userdefault->getStringForKey(_global->userInformation->getUserCaveFileNameKey(i).c_str()).size())
		{
			_global->userInformation->setUserCaveFileName(i, "未命名存档");
		}
		else
		{
			_global->userInformation->setUserCaveFileName(i, userdefault->getStringForKey(_global->userInformation->getUserCaveFileNameKey(i).c_str()));
		}
	}

	_userData->createNewUserDataDocument();
	loadUserFileData();

	/* 用户名称 */
	_global->userInformation->setUserName(_global->userInformation->getUserCaveFileName(_global->userInformation->getUserCaveFileNumber()));
	_global->userInformation->setIsUpdate(true);

	/* 显示信息 */
	switch (userdefault->getBoolForKey("SHOWINFORMATION"))
	{
	case true:
		_director->setDisplayStats(true);
		_global->userInformation->setIsShowInformation(cocos2d::ui::CheckBox::EventType::SELECTED);
		break;
	case false:
		_director->setDisplayStats(false);
		_global->userInformation->setIsShowInformation(cocos2d::ui::CheckBox::EventType::UNSELECTED);
		break;
	}

	/* 是否高帧率 */
	switch (userdefault->getBoolForKey("SHOWHIGHFPS"))
	{
	case true:
		_director->setAnimationInterval(1.0f / UserInformation::getScreenDisplayFrequency());
		_global->userInformation->setIsSelectHighFPS(cocos2d::ui::CheckBox::EventType::SELECTED);
		break;
	case false:
		_director->setAnimationInterval(1.0f / 30);
		_global->userInformation->setIsSelectHighFPS(cocos2d::ui::CheckBox::EventType::UNSELECTED);
		break;
	}

	/* 是否全屏 */
	switch (userdefault->getBoolForKey("SHOWFULLSCREEN"))
	{
	case true:
		((GLViewImpl*)_director->getOpenGLView())->setFullscreen();
		_global->userInformation->setIsSelectFullScreen(cocos2d::ui::CheckBox::EventType::SELECTED);
		break;
	case false:
		((GLViewImpl*)_director->getOpenGLView())->setWindowed(1280, 720);
		_global->userInformation->setIsSelectFullScreen(cocos2d::ui::CheckBox::EventType::UNSELECTED);
		break;
	}

	/* 是否拉伸显示 */
	switch (userdefault->getBoolForKey("STRETCHINGSHOW"))
	{
	case true:
		_global->userInformation->setIsSelectStretchingShow(cocos2d::ui::CheckBox::EventType::SELECTED);
		_director->getOpenGLView()->setDesignResolutionSize(_director->getWinSize().width, _director->getWinSize().height, ResolutionPolicy::EXACT_FIT);
		break;
	case false:
		_global->userInformation->setIsSelectStretchingShow(cocos2d::ui::CheckBox::EventType::UNSELECTED);
		_director->getOpenGLView()->setDesignResolutionSize(_director->getWinSize().width, _director->getWinSize().height, ResolutionPolicy::SHOW_ALL);
		break;
	}

	/* 是否垂直同步 */
	switch (userdefault->getBoolForKey("VERTICALSYNCHRONIZATION"))
	{
	case true:
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
		wglSwapIntervalEXT(1);
#else
		glfwSwapInterval(1);
#endif
		_global->userInformation->setIsVerticalSynchronization(CheckBox::EventType::SELECTED);
		break;
	case false:
		_global->userInformation->setIsVerticalSynchronization(CheckBox::EventType::UNSELECTED);
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
		wglSwapIntervalEXT(0);
#else
		glfwSwapInterval(0);
#endif
		break;
	}

	/* 是否隐藏鼠标 */
	_global->userInformation->setIsSelectCursorNotHide(_userData->openBoolUserData("CURSORHIDE") ?
		cocos2d::ui::CheckBox::EventType::SELECTED : cocos2d::ui::CheckBox::EventType::UNSELECTED);

	/* 是否显示缓入动画 */
	_global->userInformation->setIsEaseAnimation(_userData->openBoolUserData("EASEANIMATION") ?
		cocos2d::ui::CheckBox::EventType::SELECTED : cocos2d::ui::CheckBox::EventType::UNSELECTED);

	if (!userdefault->getBoolForKey("UPDATE0619"))
	{
		changeFiles();
		userdefault->setBoolForKey("UPDATE0619", true);
	}
}

void LoadingScene::loadUserFileData()
{
	if (!UserDefault::getInstance()->getBoolForKey("FIRSTRUNGAME"))
	{
		UserDefault::getInstance()->setFloatForKey("SOUNDEFFECT", 0.5f);
		UserDefault::getInstance()->setFloatForKey("GLOBALMUSIC", 0.2f);
		UserDefault::getInstance()->setBoolForKey("SHOWFULLSCREEN", true);
		UserDefault::getInstance()->setBoolForKey("SHOWHIGHFPS", true);
		UserDefault::getInstance()->setBoolForKey("SHOWINFORMATION", true);
		UserDefault::getInstance()->setBoolForKey("FIRSTRUNGAME", true);
	}

	Global::getInstance()->userInformation->setUserCaveFileNumber(UserDefault::getInstance()->getIntegerForKey("USERDATANUMBER"));      /* 存档编号 */
	Global::getInstance()->userInformation->setSoundEffectVolume(UserDefault::getInstance()->getFloatForKey("SOUNDEFFECT"));            /* 音效 */
	Global::getInstance()->userInformation->setBackGroundMusicVolume(UserDefault::getInstance()->getFloatForKey("GLOBALMUSIC"));        /* 音乐 */

	Global::getInstance()->userInformation->setKillZombiesNumbers(UserData::getInstance()->openIntUserData("KILLALLZOMBIES"));          /* 杀死僵尸数 */
	Global::getInstance()->userInformation->setUsePlantsNumbers(UserData::getInstance()->openIntUserData("USEPLANTSNUMBERS"));          /* 使用植物数量 */
	Global::getInstance()->userInformation->setIsShowEggs(UserData::getInstance()->openBoolUserData("ISBEGINSHOWEGGS"));                /* 显示彩蛋 */
	Global::getInstance()->userInformation->setCoinNumbers(UserData::getInstance()->openIntUserData("COINNUMBERS"));                    /* 金币数 */
	Global::getInstance()->userInformation->setBreakThroughNumbers(UserData::getInstance()->openIntUserData("BREAKTHROUGH"));           /* 闯关失败个数 */

	Global::getInstance()->userInformation->newUserSelectWorldData();
}

void LoadingScene::caveUserFileData()
{
	UserData::getInstance()->caveUserData("KILLALLZOMBIES", Global::getInstance()->userInformation->getKillZombiesNumbers());
	UserData::getInstance()->caveUserData("USEPLANTSNUMBERS", Global::getInstance()->userInformation->getUsePlantsNumbers());
	UserData::getInstance()->caveUserData("BREAKTHROUGH", Global::getInstance()->userInformation->getBreakThroughNumbers());
	UserData::getInstance()->caveUserData("ISBEGINSHOWEGGS", Global::getInstance()->userInformation->getIsShowEggs());
	UserData::getInstance()->caveUserData("COINNUMBERS", Global::getInstance()->userInformation->getCoinNumbers());
}

void LoadingScene::showLoadingBackGround()
{
	/* 播放音乐 */
	PlayMusic::changeBgMusic("mainmusic", true);

	/* 获取窗口大小 */
	auto const size = Director::getInstance()->getWinSize();

	/* 创建精灵 */
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile("resources/images/LoadingScene/LoadingScene.plist");
	_sprite[0] = Sprite::createWithSpriteFrameName("Cocos2dx_Logo.png");
	_sprite[1] = Sprite::createWithSpriteFrameName("PopCap_Logo.png");
	_sprite[7] = Sprite::create("resources/text/txt/About.txt");
	if (_sprite[7] == nullptr)
	{
		/* About 图片可能不存在（如精简资源包），回退为空精灵，避免后续解引用崩溃 */
		CCLOG("LoadingScene: resources/text/txt/About.txt not found, using empty sprite");
		_sprite[7] = Sprite::create();
	}
	_sprite[2] = Sprite::createWithSpriteFrameName("titlescreen.png");

	/* 为精灵设置名字 */
	_sprite[0]->setName("0");
	_sprite[1]->setName("1");
	_sprite[7]->setName("7");

	/* 设置精灵大小 */
	_sprite[0]->setScale(1.5f);
	_sprite[1]->setScale(1.5f);
	_sprite[2]->setContentSize(size);
	_sprite[7]->setScale(1.5f);

	/* 设置精灵的位置 */
	_sprite[0]->setPosition(size / 2);
	_sprite[1]->setPosition(size / 2);
	_sprite[7]->setPosition(size / 2);
	_sprite[2]->setPosition(size / 2);

	/* 设置精灵透明度 */
	_sprite[0]->setOpacity(0);
	_sprite[1]->setOpacity(0);
	_sprite[7]->setOpacity(0);
	_sprite[2]->setOpacity(0);

	/* 把精灵加载到场景中 */
	this->addChild(_sprite[0]);
	this->addChild(_sprite[1]);
	this->addChild(_sprite[7]);
	this->addChild(_sprite[2]);

	/* 设置精灵不可见 */
	_sprite[1]->setVisible(false);
	_sprite[7]->setVisible(false);
	_sprite[2]->setVisible(false);

	/* 设置精灵动作 */
	_sprite[0]->runAction(Sequence::create(FadeIn::create(1.f), 
		FadeOut::create(1.f), CallFuncN::create(CC_CALLBACK_1(LoadingScene::runLoGoCallBack, this, 1)), NULL));
}

void LoadingScene::runLoGoCallBack(Node* node, const int& ID)
{
	switch (ID)
	{
	case 1:
		this->removeChildByName("0"); /* 从场景中移除名字为0的孩子 */
		_sprite[1]->setVisible(true);  /* 设置精灵1可见 */
		_sprite[1]->runAction(Sequence::create(FadeIn::create(1.f), 
			FadeOut::create(1.f), CallFuncN::create(CC_CALLBACK_1(LoadingScene::runLoGoCallBack, this, 5)), NULL));
		break;
	case 2:
		this->removeChildByName("7"); /* 从场景中移除名字为7的孩子 */
		_sprite[2]->setVisible(true);  /* 设置精灵2可见 */
		_sprite[2]->runAction(Sequence::create(FadeIn::create(1.f), 
			CallFuncN::create(CC_CALLBACK_1(LoadingScene::runLoGoCallBack, this, 3)), NULL));
		break;
	case 3:
		this->showTileAndLoadingBar(); /* 展示标题和进度条 */
		break;
	case 4:
		this->beginLoadingImageAndMusic(); /* 开始加载图片和音乐 */
		break;
	case 5:
		this->removeChildByName("1"); /* 从场景中移除名字为1的孩子 */
		_sprite[7]->setVisible(true);  /* 设置精灵7可见 */
		_sprite[7]->runAction(Sequence::create(FadeIn::create(1.f), 
			FadeOut::create(1.f), CallFuncN::create(CC_CALLBACK_1(LoadingScene::runLoGoCallBack, this, 2)), NULL));
		break;
	}
}

void LoadingScene::showTileAndLoadingBar()
{
	/* 获取窗口大小 */
	auto const size = _director->getWinSize();

	/* 创建精灵 */
	_sprite[3] = Sprite::createWithSpriteFrameName("PvZ_Logo.png");
	_sprite[4] = Sprite::createWithSpriteFrameName("LoadBar_dirt.png");
	_sprite[5] = Sprite::createWithSpriteFrameName("SodRollCap.png");
	_sprite[6] = Sprite::createWithSpriteFrameName("spark.png");

	/* 创建裁剪节点 */
	auto clippingNode = ClippingNode::create();

	/* 获取第三个精灵的大小 */
	Size const SpriteSize = _sprite[3]->getContentSize();

	/* 为精灵设置初始位置 */
	_sprite[4]->setPosition(Vec2(size.width / 2, -100));
	_sprite[5]->setPosition(Vec2(10, 95));
	_sprite[6]->setPosition(Vec2(-SpriteSize.width, 0));
	clippingNode->setPosition(Vec2(size.width / 2 + 10, 1100));

	/* 为精灵设置大小 */
	_sprite[3]->setScaleX(1.25f);
	_sprite[4]->setScale(2.0f);
	_sprite[6]->setScale(2.0f);

	/* 让精灵运动起来 */
	_sprite[4]->runAction(Sequence::create(
		MoveTo::create(0.5f, Vec2(size.width / 2, 150)), 
		CallFuncN::create(CC_CALLBACK_1(LoadingScene::runLoGoCallBack, this, 4)), NULL));
	_sprite[6]->runAction(RepeatForever::create(
		Sequence::create(MoveTo::create(1.0f, Vec2(SpriteSize.width, 0)), DelayTime::create(2.0f),
		CallFunc::create([=]()
			{
				_sprite[6]->setPosition(Vec2(-SpriteSize.width, 0));
			}), nullptr)));
	clippingNode->runAction(MoveTo::create(0.5f, Vec2(size.width / 2, 900)));

	/* 加到场景中 */
	this->addChild(_sprite[4]);
	this->addChild(clippingNode);
	_sprite[4]->addChild(_sprite[5], 1);

	/* 设置裁剪节点的基本属性 */
	clippingNode->setAlphaThreshold(0.01f);    //设置alpha闸值
	clippingNode->setContentSize(SpriteSize);  //设置尺寸大小
	clippingNode->setStencil(_sprite[3]);      //设置模板stencil
	clippingNode->addChild(_sprite[3]);        //先添加标题,会完全显示出来,因为跟模板一样大小
	clippingNode->addChild(_sprite[6]);        //会被裁减

	/* 创建菜单标签 */
	_label = MenuItemLabel::create(
		Label::createWithTTF("加载中......", GAME_FONT_NAME_1, 20), 
		CC_CALLBACK_1(LoadingScene::beginGameCallBack, this));
	_label->setColor(Color3B::YELLOW);
	_label->setEnabled(false);

	/* 创建菜单 */
	auto menu = Menu::create(_label, NULL);
	menu->setPosition(150, 55);
	_sprite[4]->addChild(menu);
}

void LoadingScene::beginLoadingImageAndMusic()
{
	/* 创建进度条 */
	_loadingBar = LoadingBar::create();
	_loadingBar->loadTexture("LoadBar_grass.png", Widget::TextureResType::PLIST);
	_loadingBar->setDirection(LoadingBar::Direction::LEFT); /* 设置加载方向 */
	_loadingBar->setPosition(Vec2(150, 70));
	_sprite[4]->addChild(_loadingBar);

	/* 定时器 */
	scheduleUpdate();

	loadingText();         /* 加载文本 */
	loadingMusic();        /* 加载音乐 */
	loadingImage();        /* 加载图片 */
	loadingAnimation();    /* 加载动画 */
	throwException();      /* 抛出异常 */
}

void LoadingScene::update(float Time)
{
	if (_loadingPrecent <= 100)
	{
		_loadingBar->setPercent(_loadingPrecent);              /* 设置加载进度 */
		_sprite[5]->setScale(1 - _loadingPrecent / 170);       /* 设置精灵大小 */
		_sprite[5]->setRotation(9 * _loadingPrecent);          /* 设置精旋转度数 */
		_sprite[5]->setPosition(Vec2(10 + 290 / 100.0 * _loadingPrecent, 100 - _sprite[5]->getContentSize().height / 400 * _loadingPrecent));

		if (_loadingPrecent >= 20)  showLoadingBarFlower(0);
		if (_loadingPrecent >= 40)  showLoadingBarFlower(1);
		if (_loadingPrecent >= 60)  showLoadingBarFlower(2);
		if (_loadingPrecent >= 80)  showLoadingBarFlower(3);
		if (_loadingPrecent >= 100) showLoadingBarFlower(4);

	}
	if (_loadingPrecent >= 100) /* 如果加载完成 */
	{
		_label->setString(_global->userInformation->getGameText().find("点击开始")->second);  /* 重新设置标签文字内容 */
		auto action = TintBy::create(0.5f, 0, 255, 255);
		_label->runAction(RepeatForever::create(Sequence::create(action, action->reverse(), nullptr)));
		_sprite[5]->setVisible(false);  /* 设置精灵5为不可见 */
		_label->setEnabled(true);       /* 设置触摸可行 */
	}
}

void LoadingScene::showLoadingBarFlower(const int& ID)
{
	srand(unsigned(time(nullptr)));
	if (!_flowerVisible[ID]) /* 如果花的ID是不可见 */
	{
		/* 创建花 */
		auto flower = Sprite::createWithSpriteFrameName("sprout_petal.png");
		flower->setScale(0.1f);
		flower->setPosition(Vec2(20 + (55 + rand() % 10) * ID, 85 + rand() % 10));
		flower->runAction(ScaleTo::create(0.2f, 0.5f));
		_sprite[4]->addChild(flower);
		if (ID == 4) /* 如果ID==4 创建僵尸头*/
		{
			PlayMusic::playMusic("loadingbar_zombie");
			
			flower->setSpriteFrame(SpriteFrameCache::getInstance()->getSpriteFrameByName("ZombieHead1.png"));
		}
		else  /* 否则创建花 */
		{
			PlayMusic::playMusic("loadingbar_flower");
			
			flower->setRotation(rand() % 180);
		}

		_flowerVisible[ID] = true; /* 花ID设置为可见 */
	}
}

void LoadingScene::calculateFileNumbers()
{
	/* 自适应加载：明文 *.xml 存在时优先读取明文；否则回退读取加密 *.reanim.compiled */
	if (FileUtils::getInstance()->isFileExist("resources/Text/TextPath.xml"))
	{
		_allFileNumbers =
			openResourcesPath(_global->userInformation->getTextPath(), "resources/Text/TextPath.xml", false) +
			openResourcesPath(_global->userInformation->getImagePath(), "resources/Text/ImagePath.xml", false) +
			openResourcesPath(_global->userInformation->getMusicPath(), "resources/Text/MusicPath.xml", false) +
			openResourcesPath(_global->userInformation->getAnimationPath(), "resources/Text/AnimationPath.xml", false);
	}
	else
	{
		_allFileNumbers =
			openResourcesPath(_global->userInformation->getTextPath(), "resources/Text/TextPath.reanim.compiled", true) +
			openResourcesPath(_global->userInformation->getImagePath(), "resources/Text/ImagePath.reanim.compiled", true) +
			openResourcesPath(_global->userInformation->getMusicPath(), "resources/Text/MusicPath.reanim.compiled", true) +
			openResourcesPath(_global->userInformation->getAnimationPath(), "resources/Text/AnimationPath.reanim.compiled", true);
	}
}

void LoadingScene::setRunFirstTime()
{
	time_t tt;
	struct tm* nowtime;
	time(&tt);
	nowtime = localtime(&tt);

	if (UserDefault::getInstance()->getStringForKey("FIRSTRUNTIME").size() == 0)
	{
		UserDefault::getInstance()->setStringForKey("FIRSTRUNTIME", to_string(nowtime->tm_year + 1900) + "年 " +
			to_string(nowtime->tm_mon) + "月 " + to_string(nowtime->tm_mday) + "日 星期" + to_string(nowtime->tm_wday) + " " +
			to_string(nowtime->tm_hour) + "时 " + to_string(nowtime->tm_min) + "分 " + to_string(nowtime->tm_sec) + "秒");
	}

	UserDefault::getInstance()->setIntegerForKey("BEGINDAY", nowtime->tm_mday);
	UserDefault::getInstance()->setIntegerForKey("BEGINHOUR", nowtime->tm_hour);
	UserDefault::getInstance()->setIntegerForKey("BEGINMIN", nowtime->tm_min);
	UserDefault::getInstance()->setIntegerForKey("BEGINSEC", nowtime->tm_sec);
}

int LoadingScene::openResourcesPath(map<string, string>& Path, const std::string& xml, bool IsEncryption)
{
	tinyxml2::XMLDocument* doc = new tinyxml2::XMLDocument();

	if (IsEncryption)
	{
		std::string textpath = _files->getStringFromFile(xml);
		if (textpath.empty())
		{
			CCLOG("[LoadingScene] Resource manifest missing or empty: %s", xml.c_str());
			delete doc;
			return 0;
		}
		char* passWords = (char*)malloc(sizeof(char) * (textpath.size() + 1));

		OpenLevelData::getInstance()->decrypt(textpath, passWords);

		/* 打开资源路径 */
		doc->Parse(passWords);
		free(passWords);
	}
	else
	{
		/* 打开资源路径 */
		doc->Parse(_files->getStringFromFile(xml).c_str());
	}

	auto root = doc->RootElement();
	if (!root)
	{
		CCLOG("[LoadingScene] Failed to parse XML manifest: %s (请确认已按方案 A 将完整资源包解压至 PlantsVsZombies/Resources/resources/)", xml.c_str());
		delete doc;
		return 0;
	}
	for (auto e = root->FirstChildElement(); e; e = e->NextSiblingElement())
	{
		for (auto at = e->FirstAttribute(); at; at = at->Next())
		{
			Path.insert(pair<string, string>(at->Name(), at->Value()));
		}
	}
	delete doc;
	return Path.size();
}

void LoadingScene::throwException()
{
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
	this->runAction(Sequence::create(DelayTime::create(15.f), CallFunc::create([=]()
		{
			try
			{
				if (_loadFileNumbers > 10 && _loadFileNumbers < _allFileNumbers)
				{
					wstring str = L"糟糕！发生了一些错误，部分资源文件加载失败！\n选择“重试”重新启动游戏，选择“取消”关闭游戏。";
					PlayMusic::playMusic("buzzer", false);
					throw str;
				}
			}
			catch (wstring str)
			{
				auto yon = MessageBoxW(_director->getOpenGLView()->getWin32Window(), str.c_str(), L"资源加载异常", MB_RETRYCANCEL);
				if (yon == IDRETRY)
				{
					TCHAR szPath[MAX_PATH];
					GetModuleFileName(NULL, szPath, MAX_PATH);
					STARTUPINFO StartInfo;
					PROCESS_INFORMATION procStruct;
					memset(&StartInfo, 0, sizeof(STARTUPINFO));
					StartInfo.cb = sizeof(STARTUPINFO);
					if (!::CreateProcess((LPCTSTR)szPath, NULL, NULL, NULL, FALSE, NORMAL_PRIORITY_CLASS, NULL, NULL, &StartInfo, &procStruct))return;
					Director::getInstance()->end();
				}
				else
				{
					Director::getInstance()->end();
				}
			}
		}), nullptr));
#endif
}

void LoadingScene::checkEdition()
{
#if MYRELEASE
	const string sURLList = "https://gitee.com/GITLZ/PVZDownLoader/raw/master/edition.txt";
	_downloader->createDownloadDataTask(sURLList);
	_downloader->onDataTaskSuccess = [this](const cocos2d::network::DownloadTask& task,
		std::vector<unsigned char>& data)
	{
		string editionNetWork, editionNet;
		for (auto p : data)
		{
			editionNet += p;
			if (p != '.')
				editionNetWork += p;
		}
		
		if (std::stoul(UserInformation::getClientEdition()) < std::stoul(editionNetWork))
		{
			UserInformation::setUpdateRequired(true);
			UserInformation::setNewEditionName(editionNet);
		}
	};

	auto editionName = UserDefault::getInstance()->getStringForKey("EDITION");
	if (!editionName.empty())
	{
		if (std::stoul(UserInformation::getClientEdition()) < std::stoul(editionName))
		{
			UserInformation::setUpdateRequired(true);
			UserInformation::setNewEditionName(editionName);
		}
	}
#endif
}

void LoadingScene::changeFiles()
{
	for (int i = 0; i < 8; ++i)
	{
		auto str = FileUtils::getInstance()->getWritablePath() + "UserDataFile_" + to_string(i) + ".sav";
		remove(str.c_str());
	}

#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
	auto str = FileUtils::getInstance()->fullPathForFilename("lzres.lzpk");
	int lenbf = MultiByteToWideChar(CP_ACP, 0, str.c_str(), str.length(), 0, 0);
	wchar_t* buf = new wchar_t[lenbf];
	MultiByteToWideChar(CP_ACP, 0, str.c_str(), str.size(), buf, sizeof(wchar_t) * lenbf);
	buf[str.size()] = 0;
	SetFileAttributes(buf, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM);
#endif
}

void LoadingScene::loadingText()
{
	/*
	 * 文本来源（按优先级，map::insert 不覆盖已有键）：
	 *   1. 随包的两份 plist 文案表 GameText.xml / PlantsText.xml（覆盖全部界面与植物文案键）；
	 *   2. TextPath 中的 language.json 语言表（取 [id, info] 两列）；
	 *   3. TextPath 中其余 .xml / .plist 文本表。
	 * GameData*.reanim.compiled 是关卡数据 JSON（含 GAMEWORLD 数据），不属于 UI 文案，跳过。
	 */
	loadTextPlist("resources/Text/GameText.xml");
	loadTextPlist("resources/Text/PlantsText.xml");

	/* 循环加载文本 */
	for (auto& i : _global->userInformation->getTextPath())
	{
		std::string path = i.second;
		std::string lower = path;
		std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		if (lower.size() >= 5 && lower.compare(lower.size() - 5, 5, ".json") == 0)
		{
			loadLanguageJson(path);
		}
		else if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".xml") == 0)
		{
			loadTextPlist(path);
		}
		else if (lower.size() >= 6 && lower.compare(lower.size() - 6, 6, ".plist") == 0)
		{
			loadTextPlist(path);
		}
		/* 加载回调 */
		this->loadingTextCallBack();
	}

	ensureWorldDataKeys();
}

void LoadingScene::loadTextPlist(const std::string& path)
{
	if (!_files->isFileExist(path))
	{
		CCLOG("LoadingScene::loadTextPlist: %s not found", path.c_str());
		return;
	}
	ValueVector Text = _files->getValueVectorFromFile(path);
	auto& gameText = _global->userInformation->getGameText();
	for (auto& file : Text)
	{
		if (file.getType() != cocos2d::Value::Type::MAP)continue;
		auto file_map = file.asValueMap();
		auto id = file_map.find("id");
		auto info = file_map.find("info");
		if (id == file_map.end() || info == file_map.end())continue;
		if (id->second.getType() != cocos2d::Value::Type::STRING || info->second.getType() != cocos2d::Value::Type::STRING)continue;
		gameText.insert(pair<string, string>(id->second.asString(), info->second.asString()));
	}
}

void LoadingScene::loadLanguageJson(const std::string& path)
{
	auto& gameText = _global->userInformation->getGameText();
	std::string text = _files->getStringFromFile(path);
	if (text.empty() && path.rfind("resources/", 0) != 0)
	{
		/* 兼容以 resources/ 为搜索根目录的加载路径 */
		text = _files->getStringFromFile("resources/" + path);
	}
	if (text.empty())
	{
		CCLOG("LoadingScene::loadLanguageJson: %s not found", path.c_str());
		return;
	}
	if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
	{
		text.erase(0, 3);
	}
	rapidjson::Document doc;
	doc.Parse(text.c_str());
	if (doc.HasParseError() || !doc.IsObject())
	{
		CCLOG("LoadingScene::loadLanguageJson: %s parse error", path.c_str());
		return;
	}
	std::string lang = UserDefault::getInstance()->getStringForKey("GAMELANGUAGE");
	if (lang.empty() || !doc.HasMember(lang.c_str()) || !doc[lang.c_str()].IsArray())
	{
		lang = "中文";
	}
	if (!doc.HasMember(lang.c_str()) || !doc[lang.c_str()].IsArray())
	{
		CCLOG("LoadingScene::loadLanguageJson: language table \"%s\" missing in %s", lang.c_str(), path.c_str());
		return;
	}
	const rapidjson::Value& rows = doc[lang.c_str()];
	int loaded = 0;
	for (rapidjson::SizeType i = 0; i < rows.Size(); ++i)
	{
		const rapidjson::Value& row = rows[i];
		if (!row.IsArray() || row.Size() < 2)continue;
		if (!row[0].IsString() || !row[1].IsString())continue;
		gameText.insert(pair<string, string>(row[0].GetString(), row[1].GetString()));
		loaded++;
	}
	CCLOG("LoadingScene::loadLanguageJson: loaded %d entries for language \"%s\"", loaded, lang.c_str());
}

void LoadingScene::ensureWorldDataKeys()
{
	auto& textPath = _global->userInformation->getTextPath();
	/* World_1 / MirrorWorld_1 读取关卡数据时使用 GAMEWORLD_1DATAS(_DIF) 键 */
	const std::pair<const char*, const char*> alias[] = {
		{ "GAMEWORLD_1DATAS", "GameDataModernWorld" },
		{ "GAMEWORLD_1DATAS_DIF", "GameDataModernWorldDif" },
	};
	for (const auto& a : alias)
	{
		if (textPath.find(a.first) == textPath.end())
		{
			auto src = textPath.find(a.second);
			if (src != textPath.end())
			{
				textPath.insert(pair<string, string>(a.first, src->second));
			}
			else
			{
				CCLOG("LoadingScene::ensureWorldDataKeys: %s missing in TextPath", a.second);
			}
		}
	}

	/* 选卡与种植预览使用的动画键 "SunFlower_2" 是贴图名，Spine 资源键为 "SunFlower" */
	auto& animationPath = _global->userInformation->getAnimationPath();
	if (animationPath.find("SunFlower_2") == animationPath.end())
	{
		auto src = animationPath.find("SunFlower");
		if (src != animationPath.end())
		{
			animationPath.insert(pair<string, string>("SunFlower_2", src->second));
		}
	}
}

void LoadingScene::loadingImage()
{
	/* 循环加载图片 */
	for (auto& i : _global->userInformation->getImagePath())
	{
		_director->getTextureCache()->addImageAsync(i.second + "pvr.ccz", [=](Texture2D* texture)
			{
				SpriteFrameCache::getInstance()->addSpriteFramesWithFile(i.second + "plist", texture);
				_loadFileNumbers++;     /* 文件数加一 */
				_loadingPrecent = ((_loadFileNumbers * 1.0f) / _allFileNumbers) * 100;  /* 计算加载的百分比 */
			});
	}
}

void LoadingScene::loadingMusic()
{
	/* 循环加载音乐 */
	for (auto& i : _global->userInformation->getMusicPath())
	{
		AudioEngine::preload(i.second, [=](bool isSucceed)
			{
				if (isSucceed)/* 如果加载成功 */
				{
					_loadFileNumbers++;     /* 文件数加一 */
					_loadingPrecent = ((_loadFileNumbers * 1.0f) / _allFileNumbers) * 100;  /* 计算加载的百分比 */
				}
			});
	}
}

void LoadingScene::loadingAnimation()
{
	/* 循环加载动画 */
	for (auto& i : _global->userInformation->getAnimationPath())
	{
		/* 别名键指向已加载的数据时直接复用，避免重复解析 */
		auto loaded = _global->userInformation->getAnimationData().find(i.second);
		if (loaded != _global->userInformation->getAnimationData().end())
		{
			_global->userInformation->getAnimationData()[i.first] = loaded->second;
			this->loadingAnimationCallBack();
			continue;
		}

		/* 临时存储文件名字 */
		char JsonName[128], AtlasName[128];

		/* 转换 */
		snprintf(JsonName, 128, "resources/Animations/compiled/%s.compiled", (i.second).c_str());
		snprintf(AtlasName, 128, "resources/Animations/reanim/%s.reanim", (i.second).c_str());

		/* 加载 */
		spSkeletonJson* json = spSkeletonJson_createWithLoader((spAttachmentLoader*)Cocos2dAttachmentLoader_create(spAtlas_createFromFile(AtlasName, nullptr)));
		auto skeletonData = spSkeletonJson_readSkeletonDataFile(json, JsonName);
		spSkeletonJson_dispose(json);

		/* 把加载到的动画放入map中*/
		_global->userInformation->getAnimationData().insert(pair<string, spSkeletonData*>(i.second, skeletonData));
		if (i.first != i.second)
		{
			/* 别名键（如 SunFlower_2 -> SunFlower）共享同一份骨骼数据 */
			_global->userInformation->getAnimationData().insert(pair<string, spSkeletonData*>(i.first, skeletonData));
		}

		/* 进行回调 */
		this->loadingAnimationCallBack();
	}
}

void LoadingScene::loadingTextCallBack()
{
	_loadFileNumbers++;     /* 文件数加一 */
	_loadingPrecent = ((_loadFileNumbers * 1.0f) / _allFileNumbers) * 100;  /* 计算加载的百分比 */
}

void LoadingScene::loadingAnimationCallBack()
{
	_loadFileNumbers++;     /* 文件数加一 */
	_loadingPrecent = ((_loadFileNumbers * 1.0f) / _allFileNumbers) * 100;  /* 计算加载的百分比 */
}

void LoadingScene::beginGameCallBack(Ref* pSender)
{
	PlayMusic::playMusic("buttonclick");
	_director->replaceScene(MainMenu::createScene()); /* 切换场景 */
}
