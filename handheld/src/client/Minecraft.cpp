#include "Minecraft.h"
#include "../locale/I18n.h"
#include <ctime>
#include <cstdio>
#include "../platform/ExitTrace.h"
#ifndef STANDALONE_SERVER
#include "gui/screens/DisconnectionScreen.h"
#include "gui/screens/WelcomeScreen.h"
#endif
#ifdef WIN32
extern void setWin32TouchInputEnabled(bool enabled);
extern void setWin32GuiInputEnabled(bool enabled);
#endif

#if defined(APPLE_DEMO_PROMOTION)
    #define NO_NETWORK
#endif

#if defined(RPI)
	#define CREATORMODE
#endif

#include "../network/RakNetInstance.h"
#include "../network/ClientSideNetworkHandler.h"
#include "../network/ServerSideNetworkHandler.h"
//#include "../network/Packet.h"
#include "../world/entity/player/Inventory.h"
#include "../world/level/chunk/ChunkCache.h"
#include "../world/level/tile/Tile.h"
#include "../world/level/tile/entity/ChestTileEntity.h"
#include "../world/level/material/Material.h"
#include "../world/level/storage/LevelStorageSource.h"
#include "../world/level/storage/LevelStorage.h"
#include "../world/level/storage/ExternalFileLevelStorage.h"
#include "../world/level/storage/ExternalFileLevelStorageSource.h"
#include "player/input/KeyboardInput.h"
#ifndef STANDALONE_SERVER
#include "player/input/touchscreen/TouchInputHolder.h"
#endif
#include "player/LocalPlayer.h"
#include "gamemode/CreativeMode.h"
#include "gamemode/SurvivalMode.h"
#include "player/LocalPlayer.h"
#ifndef STANDALONE_SERVER
#include "particle/ParticleEngine.h"
#include "gui/Screen.h"
#include "gui/Font.h"
#include "gui/components/Button.h"
#include "../platform/input/Keyboard.h"
#include "gui/screens/RenameMPLevelScreen.h"
#include "gui/screens/ProgressScreen.h"
#include "sound/SoundEngine.h"
#endif
#include "../platform/CThread.h"
#include "../platform/input/Mouse.h"
#include "../AppPlatform.h"
#include "../Performance.h"
#include "../LicenseCodes.h"
#include "../util/PerfTimer.h"
#include "../util/PerfRenderer.h"
#include "player/input/MouseBuildInput.h"
#include "../platform/input/TouchTrace.h"

#include "../world/Facing.h"
#include <cstdlib>

#include "../network/packet/PlaceBlockPacket.h"

#include "player/input/IInputHolder.h"
#ifndef STANDALONE_SERVER
#include "player/input/touchscreen/TouchscreenInput.h"

#include "player/input/ControllerTurnInput.h"
#include "player/input/XperiaPlayInput.h"

#endif

#include "player/input/MouseTurnInput.h"
#include "../world/entity/MobFactory.h"
#include "../world/level/MobSpawner.h"
#include "../util/Mth.h"
#include "../network/packet/InteractPacket.h"
#ifndef STANDALONE_SERVER
#include "gui/screens/PrerenderTilesScreen.h"
#include "renderer/Textures.h"
#include "renderer/Tesselator.h"
#include "../world/level/GrassColor.h"
#include "../world/level/FoliageColor.h"
#include "gui/screens/DeathScreen.h"
#endif

#include "../network/packet/RespawnPacket.h"
#include "IConfigListener.h"
#include "../world/entity/MobCategory.h"
#ifndef STANDALONE_SERVER
#include "gui/screens/FurnaceScreen.h"
#endif
#include "../world/Difficulty.h"
#include "../server/ServerLevel.h"
#ifdef CREATORMODE
#include "../server/CreatorLevel.h"
#endif
#include "../network/packet/AdventureSettingsPacket.h"
#include "../network/packet/SetSpawnPositionPacket.h"
#include "../network/command/CommandServer.h"
#include "gamemode/CreatorMode.h"
#ifndef STANDALONE_SERVER
#include "gui/screens/ArmorScreen.h"
#endif
#include "../world/level/levelgen/synth/ImprovedNoise.h"
#ifndef STANDALONE_SERVER
#include "renderer/tileentity/TileEntityRenderDispatcher.h"
#endif

#ifndef STANDALONE_SERVER
#include "renderer/ptexture/DynamicTexture.h"
#include "renderer/GameRenderer.h"
#include "renderer/ItemInHandRenderer.h"
#include "renderer/LevelRenderer.h"
#include "renderer/entity/EntityRenderDispatcher.h"
#include "gui/Screen.h"
#include "gui/Font.h"
#include "gui/screens/RenameMPLevelScreen.h"
#include "sound/SoundEngine.h"
#endif

#include <exception>
#include <cstdio>

#ifndef STANDALONE_SERVER
class LegacyWorldFormatScreen final : public Screen
{
	typedef Screen super;

public:
	LegacyWorldFormatScreen(const std::string& levelId,
		bool conversionStarted = false,
		bool finiteWorldUpgrade = false)
		: backButton(NULL),
		  convertButton(NULL),
		  _levelId(levelId),
		  _statusMessage(),
		  _conversionStarted(conversionStarted),
		  _finiteWorldUpgrade(finiteWorldUpgrade)
	{
	}

	~LegacyWorldFormatScreen() override
	{
		delete backButton;
		delete convertButton;
	}

	void init() override
	{
		// Select the native button artwork from the independent UI mode.
		if (minecraft->options.javaUi)
		{
			backButton = new Button(1, "Back");
			convertButton = new Button(2,
				_finiteWorldUpgrade ? "Upgrade" : "Convert");
		}
		else
		{
			backButton = new Touch::TButton(1, "Back");
			convertButton = new Touch::TButton(2,
				_finiteWorldUpgrade ? "Upgrade" : "Convert");
		}

		backButton->width = 128;
		backButton->height = 24;
		convertButton->width = 128;
		convertButton->height = 24;
		buttons.push_back(convertButton);
		buttons.push_back(backButton);
		tabButtons.push_back(convertButton);
		tabButtons.push_back(backButton);
		if (_conversionStarted)
		{
			convertButton->active = false;
			backButton->active = false;
		}
	}

	void setupPositions() override
	{
		const int gap = 8;
		const int totalWidth = convertButton->width + gap + backButton->width;
		const int left = (width - totalWidth) / 2;
		convertButton->x = left;
		backButton->x = left + convertButton->width + gap;
		convertButton->y = backButton->y = height / 2 + 24;
	}

	void render(int xm, int ym, float a) override
	{
		// This screen is shown before a Level is attached.  Use the native dirt
		// background and MC font, as the UWP error screen does.
		renderDirtBackground(0);
		if (_conversionStarted)
		{
			drawCenteredString(font,
				_finiteWorldUpgrade ? "Upgrading finite world..." :
				"Converting world...",
				width / 2, height / 2 - 42, 0xffffff);
			drawCenteredString(font,
				_finiteWorldUpgrade ?
				"The original world will not be changed." :
				"Ordinary entities will not be migrated.",
				width / 2, height / 2 - 26, 0xffffff);

			const int progress = minecraft->getLegacyWorldConversionProgress();
			char progressText[32];
			sprintf(progressText, "%d%%", progress);
			drawCenteredString(font, progressText,
				width / 2, height / 2 - 10, 0xffffff);

			const int barWidth = 200;
			const int barHeight = 4;
			const int barX = width / 2 - barWidth / 2;
			const int barY = height / 2 + 12;
			const int filledWidth = barWidth * progress / 100;
			glDisable2(GL_TEXTURE_2D);
			Tesselator& t = Tesselator::instance;
			t.begin();
			t.color(0x808080);
			t.vertex((float)barX, (float)barY, 0);
			t.vertex((float)barX, (float)(barY + barHeight), 0);
			t.vertex((float)(barX + barWidth), (float)(barY + barHeight), 0);
			t.vertex((float)(barX + barWidth), (float)barY, 0);
			t.color(0x80ff80);
			t.vertex((float)barX, (float)barY, 0);
			t.vertex((float)barX, (float)(barY + barHeight), 0);
			t.vertex((float)(barX + filledWidth),
				(float)(barY + barHeight), 0);
			t.vertex((float)(barX + filledWidth), (float)barY, 0);
			t.draw();
			glEnable2(GL_TEXTURE_2D);
		}
		else
		{
			drawCenteredString(font,
				_finiteWorldUpgrade ?
				"Create a new Infinite copy of this finite world." :
				"This world is in an unsupported legacy format.",
				width / 2, height / 2 - 42, 0xffffff);
			drawCenteredString(font,
				_finiteWorldUpgrade ?
				"Existing chunks stay in place; new chunks can generate outside." :
				"Convert it to a new copy before opening it.",
				width / 2, height / 2 - 26, 0xffffff);
		}
		if (!_statusMessage.empty())
			drawCenteredString(font, _statusMessage.c_str(),
				width / 2, height / 2 - 10, 0xffffff);
		super::render(xm, ym, a);
	}

	void buttonClicked(Button* button) override
	{
		if (button == backButton)
		{
			if (!_conversionStarted)
				minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
		}
		else if (button == convertButton)
		{
			const bool started = _finiteWorldUpgrade ?
				minecraft->startFiniteWorldUpgrade(_levelId) :
				minecraft->startLegacyWorldConversion(_levelId);
			if (started)
			{
				_conversionStarted = true;
				convertButton->active = false;
				backButton->active = false;
			}
			else
			{
				_statusMessage = "A conversion is already in progress.";
			}
		}
	}

	void tick() override
	{
		if (!_conversionStarted ||
			!minecraft->isLegacyWorldConversionFinished())
			return;

		const bool succeeded = minecraft->legacyWorldConversionSucceeded();
		minecraft->finishLegacyWorldConversion();
		_conversionStarted = false;
		if (succeeded)
		{
			// The converter creates a separate world directory. Return to the
			// world list so the newly created copy can be selected normally.
			minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
		}
		else
		{
			_statusMessage = _finiteWorldUpgrade ?
				"Upgrade failed. The original world was not changed." :
				"Conversion failed. The original world was not changed.";
			convertButton->active = true;
			backButton->active = true;
		}
	}

	bool handleBackEvent(bool isDown) override
	{
		if (!isDown && !_conversionStarted)
			minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
		return true;
	}

	bool isInGameScreen() override
	{
		return false;
	}

protected:
	void keyPressed(int eventKey) override
	{
		if (eventKey == Keyboard::KEY_ESCAPE)
		{
			if (!_conversionStarted)
				minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
			return;
		}
		super::keyPressed(eventKey);
	}

private:
	Button* backButton;
	Button* convertButton;
	std::string _levelId;
	std::string _statusMessage;
	bool _conversionStarted;
	bool _finiteWorldUpgrade;
};
#endif

static void checkGlError(const char* tag) {
#ifdef GLDEBUG
	while (1) {
        const int errCode = glGetError();
        if (errCode == GL_NO_ERROR) break;

		LOGE("################\nOpenGL-error @ %s : #%d\n", tag, errCode);
	}
#endif /*GLDEBUG*/
}

/*static*/
const char* Minecraft::progressMessages[] = {
	"Locating server",
	"Building terrain",
	"Preparing",
	"Saving chunks"
};

int Minecraft::customDebugId = Minecraft::CDI_NONE;

#if defined(_MSC_VER)
	#pragma warning( disable : 4355 ) // 'this' pointer in initialization list which is perfectly legal
#endif

bool Minecraft::useAmbientOcclusion = false;

Minecraft::Minecraft()
:	user(NULL),
	level(NULL),
	player(NULL),
	cameraTargetPlayer(NULL),
	levelRenderer(NULL),
	gameRenderer(NULL),
#ifndef STANDALONE_SERVER
	particleEngine(NULL),
	_perfRenderer(NULL),
#endif
	_commandServer(NULL),
#ifndef STANDALONE_SERVER
	textures(NULL),
#endif
	lastTickTime(-1),
	lastTime(0),
	ticksSinceLastUpdate(0),
	gameMode(NULL),
	mouseGrabbed(false),
	missTime(0),
	pause(false),
	_running(false),
	_legacyStorageRejected(false),
	_legacyConversionRunning(false),
	_legacyConversionFinished(false),
	_legacyConversionSucceeded(false),
	_legacyConversionProgress(0),
	_finiteWorldUpgrade(false),
	_optionsResetRequested(false),
	_debugScreenshotRequested(false),
	_debugScreenshotKeyHeld(false),
	_extendedMultiplayer(false),
	_pendingLeaveGame(false),
	_pendingLeaveGameRename(false),
	_processingDeferredLeaveGame(false),
	timer(20),
#ifndef STANDALONE_SERVER
	gui(this),
#endif
	netCallback(NULL),
#ifndef STANDALONE_SERVER
	screen(NULL),
	font(NULL),
#endif
	screenMutex(false),
#ifndef STANDALONE_SERVER
	scheduledScreen(NULL),
	hasScheduledScreen(false),
	soundEngine(NULL),
#endif
	ticks(0),
	isGeneratingLevel(false),
	_hasSignaledGeneratingLevelFinished(true),
	generateLevelThread(NULL),
	legacyWorldConversionThread(NULL),
	progressStagePercentage(0),
	progressStageStatusId(0),
	isLookingForMultiplayer(false),
	_licenseId(LicenseCodes::WAIT_PLATFORM_NOT_READY),
	inputHolder(0),
	_supportsNonTouchscreen(false),
#ifndef STANDALONE_SERVER
	screenChooser(this),
#endif
	width(1), height(1),
	//_respawnPlayerTicks(-1),
#ifdef __APPLE__
    _isSuperFast(false),
#endif
	_powerVr(false),
	_lightPriorityChunkValid(false),
	_lightPriorityChunkX(0),
	_lightPriorityChunkZ(0),
	commandPort(4711),
	reserved_d1(0),reserved_d2(0),
	reserved_f1(0),reserved_f2(0)
{
//#ifdef ANDROID

#if defined(NO_NETWORK)
    raknetInstance = new IRakNetInstance();
#else
	raknetInstance = new RakNetInstance();
#endif
#ifndef STANDALONE_SERVER
	soundEngine = new SoundEngine(20.0f);
	soundEngine->init(this, &options);
#endif
	//setupPieces();
}

Minecraft::~Minecraft()
{
	MCPE_EXIT_TRACE("Minecraft destructor: begin");
	MCPE_EXIT_TRACE("Minecraft destructor: delete netCallback");
	delete netCallback;
	MCPE_EXIT_TRACE("Minecraft destructor: delete raknetInstance");
	delete raknetInstance;
#ifndef STANDALONE_SERVER
	MCPE_EXIT_TRACE("Minecraft destructor: delete levelRenderer");
	delete levelRenderer;
	MCPE_EXIT_TRACE("Minecraft destructor: delete gameRenderer");
	delete gameRenderer;
	MCPE_EXIT_TRACE("Minecraft destructor: delete particleEngine");
	delete particleEngine;

	MCPE_EXIT_TRACE("Minecraft destructor: delete soundEngine");
	delete soundEngine;
#endif
	MCPE_EXIT_TRACE("Minecraft destructor: delete gameMode");
	delete gameMode;
#ifndef STANDALONE_SERVER
	MCPE_EXIT_TRACE("Minecraft destructor: delete font");
	delete font;
	MCPE_EXIT_TRACE("Minecraft destructor: delete textures");
	delete textures;

	if (screen != NULL) {
		MCPE_EXIT_TRACE("Minecraft destructor: delete screen");
		delete screen;
		screen = NULL;
	}
#endif
	if (level != NULL) {
		MCPE_EXIT_TRACE("Minecraft destructor: save level");
		level->saveGame();
		if (level->getChunkSource())
			MCPE_EXIT_TRACE("Minecraft destructor: save chunks");
		if (level->getChunkSource())
			level->getChunkSource()->saveAll(true);
		MCPE_EXIT_TRACE("Minecraft destructor: delete level storage");
		delete level->getLevelStorage();
		MCPE_EXIT_TRACE("Minecraft destructor: delete level");
		delete level;
		level = NULL;
	}

	//delete player;
	MCPE_EXIT_TRACE("Minecraft destructor: delete user");
	delete user;
	MCPE_EXIT_TRACE("Minecraft destructor: delete inputHolder");
	delete inputHolder;
	if (legacyWorldConversionThread != NULL) {
		delete legacyWorldConversionThread;
		legacyWorldConversionThread = NULL;
	}

	MCPE_EXIT_TRACE("Minecraft destructor: delete storageSource");
	delete storageSource;
	MCPE_EXIT_TRACE("Minecraft destructor: delete perfRenderer");
	delete _perfRenderer;
	MCPE_EXIT_TRACE("Minecraft destructor: delete commandServer");
	delete _commandServer;

	MCPE_EXIT_TRACE("Minecraft destructor: destroy entity dispatcher");
	MobFactory::clearStaticTestMobs();
#ifndef STANDALONE_SERVER
	EntityRenderDispatcher::destroy();
#endif
	MCPE_EXIT_TRACE("Minecraft destructor: complete");
}

void* Minecraft::legacyWorldConversion_tspawn(void* p_param)
{
	Minecraft* minecraft = static_cast<Minecraft*>(p_param);
	ExternalFileLevelStorageSource* source =
		dynamic_cast<ExternalFileLevelStorageSource*>(minecraft->storageSource);
	bool success = false;
	if (source != NULL) {
		if (minecraft->_finiteWorldUpgrade)
			success = source->convertFiniteLevelToInfiniteWithProgress(
				minecraft->_legacyConversionLevelId,
				&minecraft->_legacyConversionProgress);
		else
			success = source->convertLevelWithProgress(
				minecraft->_legacyConversionLevelId,
				&minecraft->_legacyConversionProgress);
	}

	minecraft->_legacyConversionSucceeded = success;
	minecraft->_legacyConversionFinished = true;
	minecraft->_legacyConversionRunning = false;
	return NULL;
}

bool Minecraft::startLegacyWorldConversion(const std::string& levelId)
{
	if (_legacyConversionRunning)
		return false;

	if (legacyWorldConversionThread != NULL) {
		delete legacyWorldConversionThread;
		legacyWorldConversionThread = NULL;
	}

	_legacyConversionLevelId = levelId;
	_legacyConversionProgress = 0;
	_legacyConversionSucceeded = false;
	_legacyConversionFinished = false;
	_finiteWorldUpgrade = false;
	_legacyConversionRunning = true;
	legacyWorldConversionThread = new CThread(
		Minecraft::legacyWorldConversion_tspawn, this);
	return true;
}

bool Minecraft::startFiniteWorldUpgrade(const std::string& levelId)
{
	if (_legacyConversionRunning)
		return false;

	if (legacyWorldConversionThread != NULL) {
		delete legacyWorldConversionThread;
		legacyWorldConversionThread = NULL;
	}

	_legacyConversionLevelId = levelId;
	_legacyConversionProgress = 0;
	_legacyConversionSucceeded = false;
	_legacyConversionFinished = false;
	_finiteWorldUpgrade = true;
	_legacyConversionRunning = true;
	legacyWorldConversionThread = new CThread(
		Minecraft::legacyWorldConversion_tspawn, this);
	return true;
}

#ifndef STANDALONE_SERVER
bool Minecraft::openLegacyWorldConversionScreen(const std::string& levelId)
{
	if (!startLegacyWorldConversion(levelId))
		return false;

	setScreen(new LegacyWorldFormatScreen(levelId, true));
	return true;
}

bool Minecraft::openFiniteWorldUpgradeScreen(const std::string& levelId)
{
	setScreen(new LegacyWorldFormatScreen(levelId, false, true));
	return true;
}
#endif

void Minecraft::finishLegacyWorldConversion()
{
	if (legacyWorldConversionThread != NULL) {
		delete legacyWorldConversionThread;
		legacyWorldConversionThread = NULL;
	}
	_legacyConversionRunning = false;
	_finiteWorldUpgrade = false;
}

// Only called by server
void Minecraft::selectLevel( const std::string& levelId, const std::string& levelName, const LevelSettings& settings )
{
	_legacyStorageRejected = false;
	_lightPriorityChunkValid = false;

	try
	{
#if defined(CREATORMODE)
		level = new CreatorLevel(
#else
		level = new ServerLevel(
#endif
			storageSource->selectLevel(levelId, false),
			levelName,
			settings,
			SharedConstants::GeneratorVersion);

		// note: settings is useless beyond this point, since it's
		//       either copied to LevelData (or LevelData read from file)
		setLevel(level, "Generating level");
		setIsCreativeMode(level->getLevelData()->getGameType() == GameType::Creative);
		_running = true;
	}
	catch (const std::exception& error)
	{
		if (std::string(error.what()) != "MCPEUWP_LEGACY_INFINITE_STORAGE")
			throw;

		LOGE("Refusing legacy Infinite/Sky world: %s\n", error.what());
		_legacyStorageRejected = true;
		level = NULL;
		isGeneratingLevel = false;
		_running = false;
#ifndef STANDALONE_SERVER
		Keyboard::reset();
		setScreen(new LegacyWorldFormatScreen(levelId));
#endif
	}
}

void Minecraft::setLevel(Level* level, const std::string& message /* ="" */, LocalPlayer* forceInsertPlayer /* = NULL */) {
	if (level != NULL)
		_lightPriorityChunkValid = false;
	cameraTargetPlayer = NULL;
	LOGI("Seed is %ld\n", level->getSeed());

	if (level != NULL) {
		level->raknetInstance = raknetInstance;
        gameMode->initLevel(level);

		if (!player && forceInsertPlayer)
		{
			player = forceInsertPlayer;
			player->resetPos(false);
			//level->addEntity(forceInsertPlayer);
		}
		else if (player != NULL) {
			player->resetPos(false);
			if (level != NULL) {
				level->addEntity(player);
			}
		}
		this->level = level;
		_hasSignaledGeneratingLevelFinished = false;
#ifdef STANDALONE_SERVER
		const bool threadedLevelCreation = false;
#else
		const bool threadedLevelCreation = true;
#endif

		if (threadedLevelCreation) {
			// Threaded
			// "Lock"
			isGeneratingLevel = true;
			generateLevelThread = new CThread(Minecraft::prepareLevel_tspawn, this);
		} else {
			// Non-threaded
			generateLevel("Currently not used", level);
		}
    } else {
        player = NULL;
    }

    this->lastTickTime = 0;
	this->_running = true;
}

void Minecraft::leaveGame(bool renameLevel /*=false*/)
{
    // Touch and mouse messages can both reach the pause button on Windows.
    // Once teardown has started, ignore the duplicate event instead of
    // entering the cleanup path a second time.
    if (!_running || level == NULL || isGeneratingLevel || !_hasSignaledGeneratingLevelFinished)
        return;

#ifndef STANDALONE_SERVER
	if (!_processingDeferredLeaveGame) {
		if (_pendingLeaveGame)
			return;
		_pendingLeaveGame = true;
		_pendingLeaveGameRename = renameLevel;
		setScreen(new ProgressScreen(true));
		return;
	}
#endif

	LOGI("leaveGame: begin rename=%d\n", renameLevel ? 1 : 0);
	isGeneratingLevel = false;
	bool saveLevel = level && (!level->isClientSide || renameLevel);

	LOGI("leaveGame: disconnect\n");
	if (raknetInstance)
		raknetInstance->disconnect();
	if (saveLevel) {
		// If server or wanting to save level as client, save all unsaved chunks!
		LOGI("leaveGame: save chunks begin\n");
		level->getChunkSource()->saveAll(true);
		LOGI("leaveGame: save chunks end\n");
	}

	LOGI("Clearing levels\n");

	cameraTargetPlayer = NULL;
#ifndef STANDALONE_SERVER
	levelRenderer->setLevel(NULL);
	particleEngine->setLevel(NULL);
#endif
	LOGI("leaveGame: release callback and level\n");
	LOGI("Erasing callback\n");
	delete netCallback;
	netCallback = NULL;

	LOGI("Erasing level\n");
	if (level != NULL) {
		delete level->getLevelStorage();
		delete level;
		level = NULL;
	}
	//delete player;
	player = NULL;
	cameraTargetPlayer = NULL;
	_lightPriorityChunkValid = false;

	_running = false;
	LOGI("leaveGame: cleanup complete\n");
#ifndef STANDALONE_SERVER
	if (renameLevel) {
		setScreen(new RenameMPLevelScreen(LevelStorageSource::TempLevelId));
	}
	else
		screenChooser.setScreen(SCREEN_STARTMENU);
#endif
}

void Minecraft::prepareLevel(const std::string& title) {
	LOGI("status: 1\n");
	progressStageStatusId = 1;

	Stopwatch A, B, C, D;
	A.start();

	Stopwatch L;

	// Dont update lights if we load the level (ok, actually just with leveldata version=1.+(?))
	if (!level->isNew())
		level->setUpdateLights(false);

	int Max = CHUNK_CACHE_WIDTH * CHUNK_CACHE_WIDTH;
	int pp = 0;
	for (int x = 8; x < (CHUNK_CACHE_WIDTH * CHUNK_WIDTH); x += CHUNK_WIDTH) {
        for (int z = 8; z < (CHUNK_CACHE_WIDTH * CHUNK_WIDTH); z += CHUNK_WIDTH) {
            progressStagePercentage = 100 * pp++ / Max;
            //printf("level generation progress %d\n", progressStagePercentage);
			B.start();
            level->getTile(x, 64, z);
			B.stop();
			L.start();
			if (level->isNew())
				while (level->updateLights())
					;
			L.stop();
        }
    }
	A.stop();
	level->setUpdateLights(true);

	// All chunks have been loaded from the region file. Release the in-memory
	// file cache that was populated by ExternalFileLevelStorage::load() on the
	// first chunk access, freeing the RAM now that sequential reads are done.
	level->getLevelStorage()->finishPreload();

	C.start();
	for (int x = 0; x < CHUNK_CACHE_WIDTH; x++)
	{
		for (int z = 0; z < CHUNK_CACHE_WIDTH; z++)
		{
			LevelChunk* chunk = level->getChunk(x, z);
			if (chunk && !chunk->createdFromSave)
			{
				chunk->unsaved = false;
				chunk->clearUpdateMap();
			}
		}
	}
	C.stop();

	LOGI("status: 3\n");
	progressStageStatusId = 3;
	if (level->isNew()) {
		level->setInitialSpawn(); // @note: should obviously be called from Level itself
		if (level->getLevelData()->getWorldType() == WorldType::Sky
			&& level->getSharedSpawnPos().y < 0) return;
		// These early world generators may not provide all tree saplings. Put
		// the matching supply chest in fresh survival worlds before the first
		// save, using the Indev starting house when available.
		const int worldType = level->getLevelData()->getWorldType();
		if (level->getLevelData()->getGameType() == GameType::Survival &&
			Tile::chest != NULL && Tile::sapling != NULL &&
			(worldType == WorldType::Sky || worldType == WorldType::Alpha ||
			 worldType == WorldType::Indev || worldType == WorldType::EarlyInfdev)) {
			const int spawnX = level->getLevelData()->getXSpawn();
			const int spawnY = level->getLevelData()->getYSpawn();
			const int spawnZ = level->getLevelData()->getZSpawn();
			const bool includeOakSaplings = worldType == WorldType::EarlyInfdev;
			bool chestPlaced = false;
			auto placeSupplyChest = [&](int x, int z, int supportY, int chestY, int facing) -> bool {
				if (supportY < 0 || supportY >= Level::DEPTH - 1 ||
					chestY <= 0 || chestY >= Level::DEPTH)
					return false;
				const int supportTile = level->getTile(x, supportY, z);
				if (supportTile <= 0 || supportTile >= Tile::NUM_BLOCK_TYPES ||
					!Tile::tiles[supportTile] || !Tile::solid[supportTile])
					return false;
				const Material* target = level->getMaterial(x, chestY, z);
				if (target != Material::air && target != Material::plant &&
					target != Material::replaceable_plant)
					return false;
				if (!level->setTile(x, chestY, z, Tile::chest->id)) return false;
				ChestTileEntity* chest = dynamic_cast<ChestTileEntity*>(
					level->getTileEntity(x, chestY, z));
				if (chest == NULL) {
					level->setTile(x, chestY, z, 0);
					return false;
				}
				level->setData(x, chestY, z, facing);
				ItemInstance birchSaplings(Tile::sapling, 64, 2);
				ItemInstance spruceSaplings(Tile::sapling, 64, 1);
				chest->setItem(0, &birchSaplings);
				chest->setItem(1, &spruceSaplings);
				if (includeOakSaplings) {
					ItemInstance oakSaplings(Tile::sapling, 64, 0);
					chest->setItem(2, &oakSaplings);
				}
				return true;
			};
			if (worldType == WorldType::Indev) {
				// The starting house has a clear interior corner at this location.
				chestPlaced = placeSupplyChest(spawnX - 2, spawnZ - 2,
					spawnY, spawnY + 1, Facing::EAST);
			}
			for (int radius = 1; radius <= 8 && !chestPlaced; ++radius) {
				for (int dx = -radius; dx <= radius && !chestPlaced; ++dx) {
					for (int dz = -radius; dz <= radius && !chestPlaced; ++dz) {
						if (std::abs(dx) != radius && std::abs(dz) != radius) continue;
						const int x = spawnX + dx;
						const int z = spawnZ + dz;
						const int supportY = level->getTopTileY(x, z);
						const int chestY = supportY + 1;
						if (supportY < 0 || std::abs(supportY - spawnY) > 3)
							continue;
						const int facing = std::abs(dz) >= std::abs(dx)
							? (dz < 0 ? Facing::SOUTH : Facing::NORTH)
							: (dx < 0 ? Facing::EAST : Facing::WEST);
						chestPlaced = placeSupplyChest(x, z, supportY, chestY, facing);
					}
				}
			}
		}
		level->saveLevelData();
		level->getChunkSource()->saveAll(false);
		level->saveGame();
	} else {
		level->saveLevelData();
		level->loadEntities();
	}

	progressStagePercentage = -1;
	progressStageStatusId = 2;
	LOGI("status: 2\n");

	D.start();
	level->prepare();
	D.stop();

	A.print("Generate level: ");
	L.print(" - light: ");
	B.print(" - getTl: ");
	C.print(" - clear: ");
	D.print(" - prepr: ");
	progressStageStatusId = 0;
}

void Minecraft::update() {
	//LOGI("Enter Update\n");

#ifndef STANDALONE_SERVER
	// Match the UWP save transition: let one complete frame present the
	// Saving world screen before the synchronous chunk flush begins.
	if (_pendingLeaveGame) {
		const bool renameLevel = _pendingLeaveGameRename;
		_pendingLeaveGame = false;
		_pendingLeaveGameRename = false;
		_processingDeferredLeaveGame = true;
		leaveGame(renameLevel);
		_processingDeferredLeaveGame = false;
		return;
	}
#endif

	if (Options::debugGl)
		LOGI(">>>>>>>>>>\n");

	TIMER_PUSH("root");

	//if (level) {
	//	LOGI("numplayers: %d\n", level->players.size());
	//	for (int i = 0; i < level->players.size(); ++i) {
	//		Player* p = level->players[i];
	//		bool inEnt = std::find(level->entities.begin(), level->entities.end(), p) != level->entities.end();
	//		LOGI("  %p, %d, %d - in? %d\n", p, p->entityId, p->owner.ToUint32(p->owner), inEnt);
	//	}
	//}

	if (pause && level != NULL) {
		float lastA = timer.a;
		timer.advanceTime();
		timer.a = lastA;
	} else {
		timer.advanceTime();
	}

	if (raknetInstance) {
		raknetInstance->runEvents(netCallback);
	}

	TIMER_PUSH("tick");
	int toTick = timer.ticks;
	Stopwatch _tickBudget;
	_tickBudget.start();
	for (int i = 0; i < toTick; ++i, ++ticks) {
		tick(i, toTick-1);
		// Break out if ticks are taking too long — better to run the game
		// slightly slow than to freeze at 1fps in a feedback loop where
		// slow frames cause more ticks which cause slower frames.
		if (_tickBudget.stopContinue() > 0.05f) // 50ms budget for all ticks
			break;
	}

	if (level != NULL && player != NULL && !isGeneratingLevel)
	{
		const int playerChunkX = Mth::floor(player->x / CHUNK_WIDTH);
		const int playerChunkZ = Mth::floor(player->z / CHUNK_WIDTH);
		if (!_lightPriorityChunkValid ||
			playerChunkX != _lightPriorityChunkX ||
			playerChunkZ != _lightPriorityChunkZ)
		{
			// Requeue the player's 3x3 area when entering a new chunk. This
			// repairs local lighting misses without clearing distant work.
			level->forceLightUpdatesAround(playerChunkX, playerChunkZ);
			_lightPriorityChunkX = playerChunkX;
			_lightPriorityChunkZ = playerChunkZ;
			_lightPriorityChunkValid = true;
		}
	}

	TIMER_POP_PUSH("updatelights");
	if (level && !isGeneratingLevel) {
		level->setLightUpdateBudget(options.getLightUpdateBudget());
		level->setLightUpdateTimeBudget(options.getLightUpdateTimeBudget());
		level->updateLights();
	}
	TIMER_POP();

	#ifndef STANDALONE_SERVER
		if (gameMode != NULL) gameMode->render(timer.a);
		TIMER_PUSH("sound");
		soundEngine->update(player, timer.a);
		TIMER_POP_PUSH("render");
		gameRenderer->render(timer.a);
		if (_debugScreenshotRequested) {
			_debugScreenshotRequested = false;
			char filename[64];
			const time_t now = time(NULL);
		tm localTime = {};
#if defined(_WIN32)
		const bool haveLocalTime = localtime_s(&localTime, &now) == 0;
#else
		const bool haveLocalTime = localtime_r(&now, &localTime) != NULL;
#endif
		if (!haveLocalTime ||
			strftime(filename, sizeof(filename), "Screenshot_%Y-%m-%d_%H.%M.%S.png", &localTime) == 0)
			sprintf(filename, "Screenshot_%lld.png", static_cast<long long>(now));
			platform()->saveScreenshot(filename, width, height);
			gui.addMessage("Screenshot saved to Screenshots/");
		}
		TIMER_POP();
	#else
	CThread::sleep(1);
	#endif
#ifndef STANDALONE_SERVER
	Multitouch::resetThisUpdate();
#endif
	TIMER_POP();
#ifndef STANDALONE_SERVER
	checkGlError("Update finished");

	if (options.renderDebug) {
		if (!PerfTimer::enabled) {
			PerfTimer::reset();
			PerfTimer::enabled = true;
		}

		//TIMER_PUSH("debugfps");
		_perfRenderer->renderFpsMeter(1);
		checkGlError("render debug");
		//TIMER_POP();
	} else {
		PerfTimer::enabled = false;
	}
#endif
	//LOGI("Exit Update\n");
}

void Minecraft::tick(int nTick, int maxTick) {
	if (missTime > 0) missTime--;
#ifndef STANDALONE_SERVER
	if (!screen && player) {
		if (player->health <= 0) {
			setScreen(new DeathScreen());
		}
	}
#endif
	TIMER_PUSH("gameMode");
	if (level && !pause) {
		gameMode->tick();
	}

	TIMER_POP_PUSH("commandServer");
	if (level && _commandServer) {
		_commandServer->tick();
	}

	TIMER_POP_PUSH("input");
	tickInput();
#ifndef STANDALONE_SERVER
	TIMER_POP_PUSH("gui");
	gui.tick();
#endif
	//
	// Ongoing level generation in a (perhaps) different thread. When it's
	// ready, _levelGenerated() is called once and any threads are deleted.
	//
	if (isGeneratingLevel) {
		return;
	} else if (!_hasSignaledGeneratingLevelFinished) {
		if (generateLevelThread) {
			delete generateLevelThread;
			generateLevelThread = NULL;
		}
		_levelGenerated();
		// Skip the rest of this tick — let the next frame start fresh
		// so we don't process a backlog of ticks from generation time.
		return;
	}

	//
	// Normal game loop, run before or efter level generation
	//
	if (level != NULL)
	{
		if (!pause) {
#ifndef STANDALONE_SERVER
			TIMER_POP_PUSH("gameRenderer");
			gameRenderer->tick(nTick, maxTick);

			TIMER_POP_PUSH("levelRenderer");
			levelRenderer->tick();
#endif
			level->difficulty = options.difficulty;
			if (level->isClientSide) level->difficulty = Difficulty::EASY;

			TIMER_POP_PUSH("level");
			if (level->isInfinite() && level->getLevelStorage() != NULL)
				level->getLevelStorage()->loadDeferredEntities(level, 16);
			level->tickEntities();
			level->tick();
#ifndef STANDALONE_SERVER
			TIMER_POP_PUSH("animateTick");
			if (player) {
				level->animateTick(Mth::floor(player->x), Mth::floor(player->y), Mth::floor(player->z));
			}
#endif
		}
	}
#ifndef STANDALONE_SERVER
	textures->loadAndBindTexture("terrain.png");
	if (!pause && !(screen && !screen->renderGameBehind())) {
		#if !defined(RPI)
			#ifdef __APPLE__
			if (isSuperFast())
			#endif
			{
			if (nTick == maxTick) {
				TIMER_POP_PUSH("textures");
				textures->tick(true);
			}
			}
		#endif
	}
	TIMER_POP_PUSH("particles");
	particleEngine->tick();
	if (screen) {
		screenMutex = true;
		screen->tick();
		screenMutex = false;
	}

	// @note: fix to keep "isPressed" and "isReleased" as long as necessary.
	//      Most likely keyboard and mouse could/should be reset here as well.
	Multitouch::reset();
#endif
	TIMER_POP();
}

class InputRAII {
public:
	~InputRAII() {
#ifndef STANDALONE_SERVER
		Mouse::reset();
		Keyboard::reset();
#endif
	}
};

void Minecraft::tickInput() {
#ifndef STANDALONE_SERVER
	InputRAII raiiInput;
	// Spectator flight is an opt-in debug feature. If the debug option is
	// disabled while flight is active, clear the no-physics state immediately.
	if (!options.debugScreenEnabled && options.isFlying)
		setSpectatorMode(false);

	if (screen && !screen->passEvents) {
		screenMutex = true;
		screen->updateEvents();
		//screen->updateSetScreen();
		screenMutex = false;
		if (hasScheduledScreen) {
			setScreen(scheduledScreen);
			scheduledScreen = NULL;
			hasScheduledScreen = false;
		}
		return;
	}

	if (!player) {
		return;
	}

#ifdef RPI
	bool mouseDiggable = true;
	bool allowGuiClicks = !mouseGrabbed;
#else
	bool mouseDiggable = !gui.isInside(Mouse::getX(), Mouse::getY());
	bool allowGuiClicks = true;
#endif

	TIMER_PUSH("mouse");
	while (Mouse::next()) {
		//if (Mouse::getButtonState(MouseAction::ACTION_LEFT))
		//	LOGI("mouse-down-at: %d, %d\n", Mouse::getX(), Mouse::getY());
        	int passedTime = getTimeMs() - lastTickTime;
        	if (passedTime > 200) continue; // @note: As long Mouse::clear CLEARS the whole buffer, it's safe to break here
		// But since it might be rewritten anyway (and hopefully there aren't a lot of messages, we just continue.

		const MouseAction& e = Mouse::getEvent();

#ifdef RPI // If clicked when not having focus, get focus @keyboard
		if (!mouseGrabbed) {
			if (!screen && e.data == MouseAction::DATA_DOWN) {
				grabMouse();
			}
		}
#endif

		if (allowGuiClicks && e.action == MouseAction::ACTION_LEFT && e.data == MouseAction::DATA_DOWN) {
			gui.handleClick(MouseAction::ACTION_LEFT, e.x, e.y);
		}

		if (e.action == MouseAction::ACTION_WHEEL) {
			Inventory* v = player->inventory;
			int numSlots = gui.getNumSlots() - 1;
			int slot = (v->selected - e.dy + numSlots) % numSlots;
			if (slot != v->selected) {
				v->selectSlot(slot);
				gui.showSelectedItemName();
			}
		}
		/*
		if (mouseDiggable && options.useMouseForDigging) {
			if (Mouse::getEventButton() == MouseAction::ACTION_LEFT && Mouse::getEventButtonState()) {
				handleMouseClick(MouseAction::ACTION_LEFT);
				lastClickTick = ticks;
			}
			if (Mouse::getEventButton() == MouseAction::ACTION_RIGHT && Mouse::getEventButtonState()) {
				handleMouseClick(MouseAction::ACTION_RIGHT);
				lastClickTick = ticks;
			}
		}
		*/
	}

	TIMER_POP_PUSH("keyboard");
	while (Keyboard::next()) {
		int key = Keyboard::getEventKey();
		bool isPressed = (Keyboard::getEventKeyState() == KeyboardAction::KEYDOWN);
		if (key == options.keyScreenshot.key) {
			if (!isPressed) _debugScreenshotKeyHeld = false;
			else if (!_debugScreenshotKeyHeld) {
				_debugScreenshotKeyHeld = true;
				if (!screen && options.debugScreenEnabled && level && player)
					_debugScreenshotRequested = true;
			}
		}
		if (isPressed && !screen && options.debugScreenEnabled && key == options.keyChat.key) {
			screenChooser.setScreen(SCREEN_CHAT);
			continue;
		}
		// In Touch mode keyboard input is reserved for text fields in Screens
		// (which return above).  It must not also move or act in the world.
		if (useTouchscreen())
			continue;
		player->setKey(key, isPressed);

		if (isPressed) {
			gui.handleKeyPressed(key);

			#if defined(WIN32) || defined(RPI) || defined(MACOS) || defined(LINUX)
				if (key >= '0' && key <= '9') {
					int digit = key - '0';
					int slot = digit - 1;

					if (slot >= 0 && slot < gui.getNumSlots()-1 &&
						player->inventory->selected != slot) {
						player->inventory->selectSlot(slot);
						gui.showSelectedItemName();
					}

					#if defined(WIN32)
						if (digit >= 1 && GetAsyncKeyState(VK_CONTROL) < 0) {
							// Set adventure settings here!
							AdventureSettingsPacket p(level->adventureSettings);
							p.toggle((AdventureSettingsPacket::Flags)(1 << slot));
							p.fillIn(level->adventureSettings);
							raknetInstance->send(p);
						}
						if (digit == 0) {
							Pos pos((int)player->x, (int)player->y-1, (int)player->z);
							SetSpawnPositionPacket p(pos);
							raknetInstance->send(p);
						}
					#endif
				}
			#endif
			#if defined(RPI) || defined(MACOS) || defined(LINUX)
				if (key == Keyboard::KEY_E) {
					screenChooser.setScreen(SCREEN_BLOCKSELECTION);
				}
				if (!screen && key == Keyboard::KEY_O || key == 250) {
					releaseMouse();
				}
			#endif
			#if defined(MACOS) || defined(LINUX)
				if (options.debugScreenEnabled && key == Keyboard::KEY_F3) {
					options.renderDebug = !options.renderDebug;
				}
			#endif
			#if defined(WIN32)
				// Match the desktop edition's default shortcuts while retaining the
				// corresponding toggles in the options screen.
				if (key == Keyboard::KEY_F1) {
					options.hideGui = !options.hideGui;
				}

				if (key == Keyboard::KEY_F5) {
					options.cycleThirdPersonView();
				}

				// Keep the old F-key shortcut available only in creative mode and
				// when the debug functions option is enabled.
				if (key == Keyboard::KEY_F && isCreativeMode() &&
					options.debugScreenEnabled) {
					setSpectatorMode(!isSpectatorMode());
				}

				// Q is the drop-item shortcut; keyboard crafting is bound to R.
				if (!screen && key == options.keyDrop.key) {
					ItemInstance* selected = player->inventory->getSelected();
					if (selected && selected->count > 0) {
						ItemInstance* dropped = selected->copy();
						dropped->count = 1;
						player->drop(dropped, false);
						--selected->count;
						if (selected->count <= 0)
							player->inventory->clearSlot(player->inventory->selected);
					}
				}

				if (key == Keyboard::KEY_O) {
					useAmbientOcclusion = !useAmbientOcclusion;
					options.ambientOcclusion = useAmbientOcclusion;
					levelRenderer->allChanged();
				}

				if (key == Keyboard::KEY_L)
					options.viewDistance = (options.viewDistance + 1) % 4;

				if (key == Keyboard::KEY_U) {
					onGraphicsReset();
					player->heal(100);
				}

				if (key == Keyboard::KEY_B || key == 108) // Toggle the game mode
					setIsCreativeMode(!isCreativeMode());

				if (key == Keyboard::KEY_P) // Step forward in time
					level->setTime( level->getTime() + 1000);

				if (key == Keyboard::KEY_G) {
					setScreen(new ArmorScreen());
					/*
					std::vector<AABB>& boxs = level->getCubes(NULL, AABB(128.1f, 73, 128.1f, 128.9f, 74.9f, 128.9f));
					LOGI("boxes: %d\n", (int)boxs.size());
					*/
				}

				if (key == Keyboard::KEY_Y) {
					textures->reloadAll();
					player->hurtTo(2);
				}
				if (key == Keyboard::KEY_X) {
					const EntityList& entities = level->getAllEntities();
					for (int i = entities.size()-1; i >= 0; --i) {
						Entity* e = entities[i];
						if (!e->isPlayer())
							level->removeEntity(e);
					}
				}

				if (key == Keyboard::KEY_C /*|| key == 4*/) {
					player->inventory->clearInventoryWithDefault();
					// @todo: Add saving here for benchmarking
				}
				if (key == Keyboard::KEY_H) {
					setScreen( new PrerenderTilesScreen() );
				}

				if (key == Keyboard::KEY_O) {
					for (int i = Inventory::MAX_SELECTION_SIZE; i < player->inventory->getContainerSize(); ++i)
						if (player->inventory->getItem(i))
							player->inventory->dropSlot(i, false);
				}
				if (options.debugScreenEnabled && key == Keyboard::KEY_F3) {
					options.renderDebug = !options.renderDebug;
				}
				if (key == Keyboard::KEY_M) {
					options.difficulty = (options.difficulty == Difficulty::PEACEFUL)?
						Difficulty::NORMAL : Difficulty::PEACEFUL;
					//setIsCreativeMode( !isCreativeMode() );
				}

				if (options.renderDebug) {
					if (key >= '0' && key <= '9') {
						_perfRenderer->debugFpsMeterKeyPress(key - '0');
					}
				}
				if (key == Keyboard::KEY_E) {
					screenChooser.setScreen(SCREEN_BLOCKSELECTION);
				}
				if (key == 250) {  // Tab (mapped in transformKey_win32)
					releaseMouse();
				}
			#endif

			#if defined(MACOS) || defined(RPI) || defined(LINUX) || defined(WIN32)
				if (key == Keyboard::KEY_ESCAPE)
					pauseGame(false);
			#else
				if (key == 82)
					pauseGame(false);
			#endif

			#ifndef OPENGL_ES
				if (key == Keyboard::KEY_P) {
					static bool isWireFrame = false;
					isWireFrame = !isWireFrame;
					glPolygonMode(GL_FRONT, isWireFrame? GL_LINE : GL_FILL);
					//glPolygonMode(GL_BACK, isWireFrame? GL_LINE : GL_FILL);
				}
			#endif
		}
		#ifdef WIN32
			if (key == Keyboard::KEY_M) {
				for (int i = 0; i < 5 * SharedConstants::TicksPerSecond; ++i)
					level->tick();
			}
		#endif


		//if (!isPressed) LOGI("Key released: %d\n", key);

		if (!options.useMouseForDigging) {
			int passedTime = getTimeMs() - lastTickTime;
			if (passedTime > 200) continue;

			// Destroy and attack is on same button
			if (key == options.keyDestroy.key && isPressed) {
				BuildActionIntention bai(BuildActionIntention::BAI_REMOVE | BuildActionIntention::BAI_ATTACK);
				handleBuildAction(&bai);
			}
			else // Build and use/interact is on same button
			if (key == options.keyUse.key && isPressed) {
				BuildActionIntention bai(BuildActionIntention::BAI_BUILD | BuildActionIntention::BAI_INTERACT);
				handleBuildAction(&bai);
			}
		}
	}

	TIMER_POP_PUSH("tickbuild");
	BuildActionIntention bai;
	// @note: This might be a problem. This method is polling based here, but
	//        event based when using mouse (or keys..), and in java. Not quite
	//        sure just yet what way to go.
	bool buildHandled = inputHolder->getBuildInput()->tickBuild(player, &bai);
	if (buildHandled) {
		TOUCH_TRACE("[BUILD] dispatch remove=%d build=%d attack=%d interact=%d left=%d right=%d\\n",
			bai.isRemove(), bai.isBuild(), bai.isAttack(), bai.isInteract(),
			Mouse::isButtonDown(MouseAction::ACTION_LEFT), Mouse::isButtonDown(MouseAction::ACTION_RIGHT));
		if (!bai.isRemoveContinue())
			handleBuildAction(&bai);
	}

	// On touch devices Mouse pointer 0 is only a compatibility mirror for
	// menus. Letting it participate here bypasses TouchInputHolder entirely,
	// so a camera drag is interpreted as a held mouse button and keeps digging.
	bool isTryingToDestroyBlock = ((!options.useTouchScreen && options.useMouseForDigging)
			?	(Mouse::isButtonDown(MouseAction::ACTION_LEFT) && mouseDiggable)
			:	Keyboard::isKeyDown(options.keyDestroy.key))
		||	(buildHandled && bai.isRemove());

	TIMER_POP_PUSH("handlemouse");
#ifdef RPI
	handleMouseDown(MouseAction::ACTION_LEFT, isTryingToDestroyBlock);
	handleMouseClick(buildHandled && bai.isInteract()
		|| options.useMouseForDigging && Mouse::isButtonDown(MouseAction::ACTION_RIGHT));
#else
	// A build/use intention must never be forwarded as a held left-button
	// destroy operation.  Doing so made rapid right-click placement start one
	// unwanted block-break attempt before every placement.
	handleMouseDown(MouseAction::ACTION_LEFT, isTryingToDestroyBlock);
#endif

	lastTickTime = getTimeMs();

	// we have (hopefully) handled the keyboard & mouse queue and it
	// can now be emptied. If wanted, the reset could be changed to:
	// index -= numRead; // then this code doesn't have to be placed here
	// + it prepares for tick not handling all or any events.
	// update: RAII'ing instead, see above
	//Keyboard::reset();
	//Mouse::reset();

	TIMER_POP();
#endif
}

void Minecraft::handleMouseDown(int button, bool down) {
#ifndef STANDALONE_SERVER
#ifndef RPI
	if(player->isUsingItem()) {
		bool isHoldingUse = Keyboard::isKeyDown(options.keyUse.key)
			|| (!options.useTouchScreen
				&& Mouse::isButtonDown(MouseAction::ACTION_RIGHT));
		if(!down && !isHoldingUse) {
			gameMode->releaseUsingItem(player);
		}
		return;
	}
#endif
	if(player->isSleeping()) {
		return;
	}
    if (button == MouseAction::ACTION_LEFT && missTime > 0) return;
	static bool wasDestroying = false;
	if (button == MouseAction::ACTION_LEFT && down != wasDestroying) {
		TOUCH_TRACE("[DESTROY] state=%d hitType=%d left=%d right=%d\\n", down, hitResult.type,
			Mouse::isButtonDown(MouseAction::ACTION_LEFT), Mouse::isButtonDown(MouseAction::ACTION_RIGHT));
		wasDestroying = down;
	}
	if (down && hitResult.type == TILE && button == MouseAction::ACTION_LEFT && !hitResult.indirectHit) {
        int x = hitResult.x;
        int y = hitResult.y;
        int z = hitResult.z;
        gameMode->continueDestroyBlock(x, y, z, hitResult.f);
        particleEngine->crack(x, y, z, hitResult.f);
		player->swing();
    } else {
        gameMode->stopDestroyBlock();
    }
#endif
}

void Minecraft::handleMouseClick(int button) {
//	BuildActionIntention bai(
//		(button == MouseAction::ACTION_LEFT)?
//			BuildActionIntention::BAI_REMOVE
//		:	BuildActionIntention::BAI_BUILD);
//
//	handleBuildAction(&bai);
}

void Minecraft::handleBuildAction(BuildActionIntention* action) {
#ifndef STANDALONE_SERVER
	TOUCH_TRACE("[ACTION] remove=%d build=%d attack=%d interact=%d hitType=%d tile=(%d,%d,%d)\\n",
		action->isRemove(), action->isBuild(), action->isAttack(), action->isInteract(), hitResult.type,
		hitResult.x, hitResult.y, hitResult.z);
	if (action->isRemove()) {
		if (missTime > 0) return;
		player->swing();
	}
	if(player->isUsingItem())
		return;
    bool mayUse = true;

	if (!hitResult.isHit()) {
		if (action->isRemove() && !gameMode->isCreativeType()) {
			missTime = 10;
		}
    } else if (hitResult.type == ENTITY) {
        if (action->isAttack()) {
			player->swing();
			//LOGI("attacking!\n");
			InteractPacket packet(InteractPacket::Attack, player->entityId, hitResult.entity->entityId);
			raknetInstance->send(packet);
            gameMode->attack(player, hitResult.entity);
		} else if (action->isInteract()) {
			if (hitResult.entity->interactPreventDefault())
				mayUse = false;
			//LOGI("interacting!\n");
			InteractPacket packet(InteractPacket::Interact, player->entityId, hitResult.entity->entityId);
			raknetInstance->send(packet);
            gameMode->interact(player, hitResult.entity);
        }
    } else if (hitResult.type == TILE) {
		int x = hitResult.x;
        int y = hitResult.y;
        int z = hitResult.z;
        int face = hitResult.f;

		int oldTileId = level->getTile(x, y, z);
        Tile* oldTile = Tile::tiles[oldTileId];

		//bool tryDestroyBlock = false;

		if (action->isRemove()) {
			if (!oldTile)
				return;

			//LOGI("tile: %s - %d, %d, %d. b: %f - %f\n", oldTile->getDescriptionId().c_str(), x, y, z, oldTile->getBrightness(level, x, y, z), oldTile->getBrightness(level, x, y+1, z));
            level->extinguishFire(x, y, z, hitResult.f);
			gameMode->startDestroyBlock(x, y, z, hitResult.f);
        }
		else {
			ItemInstance* item = player->inventory->getSelected();
 			if (gameMode->useItemOn(player, level, item, x, y, z, face, hitResult.pos)) {
			    mayUse = false;
			    player->swing();
			#ifdef RPI
				} else if (item && item->id == ((Item*)Item::sword_iron)->id) {
					player->swing();
			#endif
			}
			if (item && item->count <= 0) {
				player->inventory->clearSlot(player->inventory->selected);
			}
			//} else if (item && item->count != oldCount) {
			//	  gameRenderer->itemInHandRenderer->itemPlaced();
			//}
		}
	}
	if (mayUse && action->isInteract()) {
		ItemInstance* item = player->inventory->getSelected();
		if (item && !player->isUsingItem()) {
			if (gameMode->useItem(player, level, item)) {
				gameRenderer->itemInHandRenderer->itemUsed();
			}
			if (item && item->count <= 0) {
				player->inventory->clearSlot(player->inventory->selected);
			}
		}
	}
#endif
}

bool Minecraft::isOnlineClient()
{
    return (level != NULL && level->isClientSide);
}

bool Minecraft::isOnline()
{
	return netCallback != NULL;
}

void Minecraft::pauseGame(bool isBackPaused) {
#ifndef STANDALONE_SERVER
	if (screen != NULL) return;
	screenChooser.setScreen(isBackPaused? SCREEN_PAUSEPREV : SCREEN_PAUSE);
#endif
}
void Minecraft::gameLostFocus() {
#ifndef STANDALONE_SERVER
	if(screen != NULL) {
		screen->lostFocus();
	}
#endif
}


void Minecraft::setScreen( Screen* screen )
{
#ifndef	STANDALONE_SERVER
	Mouse::reset();
	Multitouch::reset();
	Multitouch::resetThisUpdate();

	if (screenMutex) {
		hasScheduledScreen = true;
		scheduledScreen = screen;
		return;
	}

	if (screen != NULL && screen->isErrorScreen())
		return;
	if (screen == NULL && level == NULL)
		screen = screenChooser.createScreen(SCREEN_STARTMENU);

	if (this->screen != NULL) {
		this->screen->removed();
		delete this->screen;
	}

	this->screen = screen;
	#ifdef WIN32
	setWin32GuiInputEnabled(screen != NULL);
	#endif
	if (screen != NULL) {
		releaseMouse();
		//ScreenSizeCalculator ssc = new ScreenSizeCalculator(options, width, height);
		int screenWidth = (int)(width * Gui::InvGuiScale); //ssc.getWidth();
		int screenHeight = (int)(height * Gui::InvGuiScale); //ssc.getHeight();
		screen->init(this, screenWidth, screenHeight);

		if (screen->isInGameScreen() && level) {
			level->saveLevelData();
            level->saveGame();
        }

		//noRender = false;
	} else {
		grabMouse();
	}
#endif
}

void Minecraft::grabMouse()
{
#ifndef STANDALONE_SERVER
	// Touch look is supplied by TouchInputHolder; capturing the desktop cursor
	// is only meaningful (and only desirable) for keyboard/mouse mode.
	if (useTouchscreen()) return;
	if (mouseGrabbed) return;
	mouseGrabbed = true;
	mouseHandler.grab();
	//setScreen(NULL);
#endif
}

void Minecraft::releaseMouse()
{
#ifndef STANDALONE_SERVER
	if (!mouseGrabbed) {
		return;
	}
	if (player) {
		player->releaseAllKeys();
	}
	mouseGrabbed = false;
	mouseHandler.release();
#endif
}

bool Minecraft::useTouchscreen() {
#ifdef RPI
	return false;
#endif
	return options.useTouchScreen || !_supportsNonTouchscreen;
}
bool Minecraft::supportNonTouchScreen() {
	return _supportsNonTouchscreen;
}
void Minecraft::init()
{
	MCPE_EXIT_TRACE("Minecraft::init begin");
	options.minecraft = this;
	_supportsNonTouchscreen = !platform()->supportsTouchscreen();
#ifdef WIN32
	// A Windows machine can have a touch panel and a full keyboard/mouse.
	_supportsNonTouchscreen = true;
#endif
	options.initDefaultValues();
	MCPE_EXIT_TRACE("Minecraft::init after options");
#ifndef STANDALONE_SERVER
	checkGlError("Init enter");
	MCPE_EXIT_TRACE("Minecraft::init before Textures");

	LOGI("IS TOUCHSCREEN? %d\n", options.useTouchScreen);

	textures = new Textures(&options, platform());
	MCPE_EXIT_TRACE("Minecraft::init after Textures constructor");
	// These are Java Beta's climate lookup tables, not render textures.  Keep
	// a CPU-side copy so chunk tinting works on every graphics backend.
	TextureId grassColorId = textures->loadTexture("misc/grasscolor.png");
	MCPE_EXIT_TRACE("Minecraft::init after grass color");
	const TextureData* grassColor = textures->getTemporaryTextureData(grassColorId);
	if (grassColor) GrassColor::init(grassColor->data, grassColor->w, grassColor->h);
	TextureId foliageColorId = textures->loadTexture("misc/foliagecolor.png");
	MCPE_EXIT_TRACE("Minecraft::init after foliage color");
	const TextureData* foliageColor = textures->getTemporaryTextureData(foliageColorId);
	if (foliageColor) FoliageColor::init(foliageColor->data, foliageColor->w, foliageColor->h);
	textures->addDynamicTexture(new WaterTexture());
	textures->addDynamicTexture(new WaterSideTexture());
	gui.texturesLoaded(textures);
	MCPE_EXIT_TRACE("Minecraft::init after gui textures");

	levelRenderer = new LevelRenderer(this);
	MCPE_EXIT_TRACE("Minecraft::init after LevelRenderer");
	gameRenderer = new GameRenderer(this);
	MCPE_EXIT_TRACE("Minecraft::init after GameRenderer");
	particleEngine = new ParticleEngine(level, textures);
	MCPE_EXIT_TRACE("Minecraft::init after ParticleEngine");

	// Platform specific initialization here
	font = new Font(&options, "font/default8.png", textures);
	MCPE_EXIT_TRACE("Minecraft::init after Font");

	_perfRenderer = new PerfRenderer(this, font);
	MCPE_EXIT_TRACE("Minecraft::init after PerfRenderer");

	checkGlError("Init complete");
	MCPE_EXIT_TRACE("Minecraft::init after graphics objects");
#endif

	user = new User("TestUser", "");
	MCPE_EXIT_TRACE("Minecraft::init after User");
	setIsCreativeMode(false); // false means it's Survival Mode

#ifdef ANDROID
	if (!externalStoragePath.empty()) {
		options.setSettingsPath(externalStoragePath + "/games/com.mojang/options.txt");
	}
#elif defined(__APPLE__) && !defined(MACOS)
	if (!externalStoragePath.empty()) {
		options.setSettingsPath(externalStoragePath + "/games/com.mojang/options.txt");
	}
#elif defined(MACOS) || defined(LINUX)
	if (!externalStoragePath.empty()) {
		options.setSettingsPath(externalStoragePath + "options.txt");
	}
#endif
	// Capture this before reloadOptions() writes the default file.  Existing
	// installations keep their current setup and never see the welcome page.
	const bool firstRun = !options.hasSavedOptions();
	reloadOptions();
	MCPE_EXIT_TRACE("Minecraft::init after reloadOptions");
	if (firstRun) {
		setScreen(new WelcomeScreen());
	}

}

void Minecraft::setSize(int w, int h) {
#ifndef STANDALONE_SERVER
    transformResolution(&w, &h);

	width  = w;
	height = h;

	if (width >= 1000) {
        #ifdef __APPLE__
            Gui::GuiScale = (width > 2000)? 8.0f : 4.0f;
        #else
            Gui::GuiScale = 4.0f;
        #endif
    }
	else if (width >= 800) {
#ifdef __APPLE__
        Gui::GuiScale = 4.0f;
#else
		Gui::GuiScale = 3.0f;
#endif
    }
	else if (width >= 400)
		Gui::GuiScale = 2.0f;
	else
		Gui::GuiScale = 1.0f;

	// Apply user GUI scale override: 0=auto, then Small/Medium/Normal/Large.
	switch (options.guiScale) {
		case 1: { float s = Gui::GuiScale * 0.5f; if (s < 1.0f) s = 1.0f; Gui::GuiScale = s; } break;
		case 2: { float s = Gui::GuiScale * 0.75f; if (s < 1.0f) s = 1.0f; Gui::GuiScale = s; } break;
		case 3: break; // normal = automatic baseline
		case 4: Gui::GuiScale = Gui::GuiScale * 1.5f; break;
		default: break; // 0 = auto
	}

	Gui::InvGuiScale = 1.0f / Gui::GuiScale;
	int screenWidth  = (int)(width  * Gui::InvGuiScale);
	int screenHeight = (int)(height * Gui::InvGuiScale);

	if (platform()) {
		float pixelsPerMillimeter = options.getProgressValue(&Options::Option::PIXELS_PER_MILLIMETER);
		pixelCalc.setPixelsPerMillimeter(pixelsPerMillimeter);
		pixelCalcUi.setPixelsPerMillimeter(pixelsPerMillimeter * Gui::InvGuiScale);
	}

	Config config = createConfig(this);
	gui.onConfigChanged(config);
    
	if (screen)
		screen->setSize(screenWidth, screenHeight);

	if (inputHolder)
		inputHolder->onConfigChanged(config);
	//LOGI("Setting size: %d, %d: %f\n", width, height, Gui::InvGuiScale);

#ifdef WIN32
	char resbuf[128];
	sprintf(resbuf, "            %d x %d @ scale %.2f", width, height, Gui::GuiScale);
	//gui.addMessage(resbuf);
#endif
#endif /* STANDALONE_SERVER */
}

void Minecraft::reloadOptions() {
	options.update();
	I18n::loadLanguage(platform(), options.languageCode);
	options.save();
	bool wasTouchscreen = options.useTouchScreen;
	options.useTouchScreen = useTouchscreen();
	#ifdef WIN32
	setWin32TouchInputEnabled(options.useTouchScreen);
	#endif
	options.save();

	if ((wasTouchscreen != options.useTouchScreen) || (inputHolder == 0))
		_reloadInput();

	user->name = options.username;

	LOGI("Reloading-options\n");

    // @todo @fix Android and iOS behaves a bit differently when leaving
    //            an options screen (Android recreates OpenGL surface)
    setSize(width, height);
}

void Minecraft::_reloadInput() {
#ifndef STANDALONE_SERVER
	delete inputHolder;

#if defined(WIN32)
	if (useTouchscreen()) {
		inputHolder = new TouchInputHolder(this, &options);
	}
	else {
		inputHolder = new CustomInputHolder(
			new KeyboardInput(&options),
			new MouseTurnInput(MouseTurnInput::MODE_DELTA, width / 2, height / 2),
			new MouseBuildInput());
	}
#elif defined(MACOS) || defined(LINUX)
	inputHolder = new CustomInputHolder(
		new KeyboardInput(&options),
		new MouseTurnInput(MouseTurnInput::MODE_DELTA, width / 2, height / 2),
		new MouseBuildInput());
#else
	// 原来的代码
	if (useTouchscreen()) {
		inputHolder = new TouchInputHolder(this, &options);
	} else {
		#if defined(ANDROID) || defined(__APPLE__)
			inputHolder = new CustomInputHolder(
				new XperiaPlayInput(&options),
				new ControllerTurnInput(2, ControllerTurnInput::MODE_DELTA),
				new IBuildInput());
		#else
			inputHolder = new CustomInputHolder(
				new KeyboardInput(&options),
				new MouseTurnInput(MouseTurnInput::MODE_DELTA, width/2, height/2),
				new MouseBuildInput());
		#endif
	}
#endif

	mouseHandler.setTurnInput(inputHolder->getTurnInput());
	if (level && player) {
		player->input = inputHolder->getMoveInput();
	}
#endif
}


//
// Multiplayer
//
void Minecraft::locateMultiplayer() {
	isLookingForMultiplayer = true;

	raknetInstance->pingForHosts(19132);
	netCallback = new ClientSideNetworkHandler(this, raknetInstance);
}

void Minecraft::cancelLocateMultiplayer() {
	isLookingForMultiplayer = false;

	raknetInstance->stopPingForHosts();

	delete netCallback;
	netCallback = NULL;
}

bool Minecraft::joinMultiplayer( const PingedCompatibleServer& server )
{
	if (isLookingForMultiplayer && netCallback) {
		isLookingForMultiplayer = false;
		return raknetInstance->connect(server.address.ToString(false), server.address.GetPort());
	}
	return false;
}

bool Minecraft::joinMultiplayer(const std::string& host, int port,
	bool forceCompatibleProtocol)
{
	if (host.empty() || port < 1 || port > 65535 || raknetInstance == NULL)
		return false;
	cancelLocateMultiplayer();
	netCallback = new ClientSideNetworkHandler(this, raknetInstance,
		forceCompatibleProtocol, host, port);
	if (!raknetInstance->connect(host.c_str(), port)) {
		delete netCallback;
		netCallback = NULL;
		return false;
	}
	return true;
}

void Minecraft::hostMultiplayer(int port) {
    // Tear down last instance
    raknetInstance->disconnect();
    delete netCallback;
    netCallback = NULL;

#if !defined(NO_NETWORK)
	netCallback = new ServerSideNetworkHandler(this, raknetInstance);
    #ifdef STANDALONE_SERVER
        raknetInstance->host(user->name, port, 16);
    #else
        raknetInstance->host(user->name, port);
    #endif
#endif
}

//
// Level generation
//
/*static*/

	void* Minecraft::prepareLevel_tspawn(void *p_param)
{
	Minecraft* mc = (Minecraft*) p_param;
	mc->generateLevel("Currently not used", mc->level);
	return 0;
}

void Minecraft::generateLevel( const std::string& message, Level* level )
{
	Stopwatch s;
	s.start();
	prepareLevel(message);
	s.stop();
	s.print("Level generated: ");

	// "Unlock"
	isGeneratingLevel = false;
}

void Minecraft::_levelGenerated()
{
	if (level->getLevelData()->getWorldType() == WorldType::Sky) {
		// A failed initial search is already final; do not repeat it on the UI thread.
		if (level->getSharedSpawnPos().y >= 0) level->validateSpawn();
		if (level->getSharedSpawnPos().y < 0) {
			_hasSignaledGeneratingLevelFinished = true;
			leaveGame();
#ifndef STANDALONE_SERVER
			setScreen(new DisconnectionScreen("Sky: no safe spawn found nearby."));
#endif
			return;
		}
	}
#ifndef STANDALONE_SERVER
	if (player == NULL) {
		player = (LocalPlayer*) gameMode->createPlayer(level);
		gameMode->initPlayer(player);
	}

	if (player) {
		player->input = inputHolder->getMoveInput();
	}

	if (levelRenderer != NULL) levelRenderer->setLevel(level);
	if (particleEngine != NULL) particleEngine->setLevel(level);

	gameMode->adjustPlayer(player);
	gui.onLevelGenerated();
	if (level->getLevelData()->takeAlphaWinterDiscoveryMessage()) {
		std::string goldColor(1, static_cast<char>(0xA7));
		goldColor += "6";
		gui.addMessage(goldColor + I18n::get("message.discovery.winter"));
		level->saveLevelData();
	}
	if (level->getLevelData()->takeInfdevDiscoveryMessage()) {
		std::string goldColor(1, static_cast<char>(0xA7));
		goldColor += "6";
		gui.addMessage(goldColor + I18n::get("message.discovery.infdev"));
		level->saveLevelData();
	}
#endif

	level->validateSpawn();
	level->loadPlayer(player, true);
	// if we are client side, we trust the server to have given us a correct position
	if (player && !level->isClientSide) {
		player->resetPos(false);
	}

	this->cameraTargetPlayer = player;

	if (raknetInstance->isServer())
		raknetInstance->announceServer(user->name);

	if (netCallback) {
		netCallback->levelGenerated(level);
	}

#if defined(WIN32) || defined(RPI)
	if (_commandServer) {
		delete _commandServer;
	}
	_commandServer = new CommandServer(this);
	_commandServer->init(commandPort);
#endif

	// Hack to (hopefully) get the players to show (note: in LevelListener
	// instead, since adding yourself always generates a entityAdded)
	//EntityRenderDispatcher::getInstance()->onGraphicsReset();
	_hasSignaledGeneratingLevelFinished = true;

	// Reset the timer so the game loop doesn't try to catch up with ticks
	// that accumulated during level generation (which can take 6+ seconds).
	timer.skipTime();
}

Player* Minecraft::respawnPlayer(int playerId) {
	for (unsigned int i = 0; i < level->players.size(); ++i) {
		if (level->players[i]->entityId == playerId) {
			resetPlayer(level->players[i]);
			return level->players[i];
		}
	}
	return NULL;
}

void Minecraft::resetPlayer(Player* player) {
	level->validateSpawn();
	player->reset();

	Pos p;
	if(player->hasRespawnPosition()) {
		p = player->getRespawnPosition();
	}
	else {
		p = level->getSharedSpawnPos();
	}
	player->setPos((float)p.x + 0.5f, (float)p.y + 1.0f, (float)p.z + 0.5f);
	player->resetPos(true);

	if (isCreativeMode())
		player->inventory->clearInventoryWithDefault();
}

void Minecraft::respawnPlayer() {
	// RESET THE FRACKING PLAYER HERE
	//bool slowCheck = false;
	//for (int i = 0; i < level->entities.size(); ++i)
	//	if (level->entities[i] == player) slowCheck = true;
	//
	//LOGI("Has entity? %d, %d\n", level->getEntity(player->entityId), slowCheck);

	resetPlayer(player);

	// tell server (or other client) that we re-spawned
	RespawnPacket packet(player);
	raknetInstance->send(packet);
}

void Minecraft::onGraphicsReset()
{
#ifndef STANDALONE_SERVER
	textures->clear();
	
	font->onGraphicsReset();
	gui.onGraphicsReset();

	if (levelRenderer) levelRenderer->onGraphicsReset();
	if (gameRenderer) gameRenderer->onGraphicsReset();

	EntityRenderDispatcher::getInstance()->onGraphicsReset();
	TileEntityRenderDispatcher::getInstance()->onGraphicsReset();
#endif
}

int Minecraft::getProgressStatusId() {
	return progressStageStatusId;
}

const char* Minecraft::getProgressMessage()
{
	return progressMessages[progressStageStatusId];
}

bool Minecraft::isLevelGenerated()
{
	return level != NULL && !isGeneratingLevel;
}

LevelStorageSource* Minecraft::getLevelSource()
{
	return storageSource;
}

int Minecraft::getLicenseId() {
	if (!LicenseCodes::isReady(_licenseId))
		_licenseId = platform()->checkLicense();
	return _licenseId;
}

void Minecraft::audioEngineOn() {
#ifndef STANDALONE_SERVER
    soundEngine->enable(true);
#endif
}
void Minecraft::audioEngineOff() {
#ifndef STANDALONE_SERVER
    soundEngine->enable(false);
#endif
}

void Minecraft::setIsCreativeMode(bool isCreative)
{
	if (!isCreative && options.isFlying) {
		options.isFlying = false;
		if (player)
			player->noPhysics = false;
	}

#ifdef CREATORMODE
	delete gameMode;
	gameMode = new CreatorMode(this);
	_isCreativeMode = true;
#else
	if (!gameMode || isCreative != _isCreativeMode)
	{
		delete gameMode;
		if (isCreative) gameMode = new CreativeMode(this);
		else			gameMode = new SurvivalMode(this);
		_isCreativeMode = isCreative;
	}
#endif
	if (player)
		gameMode->initAbilities(player->abilities);
}

bool Minecraft::isCreativeMode() {
	return _isCreativeMode;
}

bool Minecraft::isSpectatorMode() const
{
	return options.debugScreenEnabled && options.isFlying &&
		player != NULL && player->noPhysics;
}

void Minecraft::setSpectatorMode(bool enabled)
{
	if (!enabled || !isCreativeMode() || !options.debugScreenEnabled)
		enabled = false;

	options.isFlying = enabled;
	if (player != NULL)
		player->noPhysics = enabled;
}

bool Minecraft::isKindleFire(int kindleVersion) {
	if (kindleVersion != 1)
		return false;

	std::string model = platform()->getPlatformStringVar(PlatformStringVars::DEVICE_BUILD_MODEL);
	std::string modelLower(model);
	std::transform(modelLower.begin(), modelLower.end(), modelLower.begin(), tolower);

	return (modelLower.find("kindle") != std::string::npos) && (modelLower.find("fire") != std::string::npos);
}

bool Minecraft::transformResolution(int* w, int* h)
{
	bool changed = false;

	// Kindle Fire 1: reporting wrong height in
	// certain cases (e.g. after screen lock)
	if (isKindleFire(1) && *h >= 560 && *h <= 620) {
		*h = 580;
		changed = true;
	}

	return changed;
}

ICreator* Minecraft::getCreator()
{
#ifdef CREATORMODE
	return ((CreatorMode*)gameMode)->getCreator();
#else
	return NULL;
#endif
}

void Minecraft::optionUpdated( const Options::Option* option, bool value ) {
	if ((option == &Options::Option::BETA_VISUALS || option == &Options::Option::GRAPHICS) && levelRenderer != NULL) {
		// Grass and leaf tint is baked into chunk meshes, so switching the
		// presentation mode must invalidate them immediately.
		levelRenderer->allChanged();
	}
	#ifndef STANDALONE_SERVER
	if (option == &Options::Option::JAVA_UI) {
		// Java/PE presentation affects both the hotbar and screen layout.  Reuse
		// the normal resize path so the change is visible without leaving the
		// options screen or resizing the window manually.
		setSize(width, height);
	}
	#endif
	if(netCallback != NULL && option == &Options::Option::SERVER_VISIBLE) {
		ServerSideNetworkHandler* ss = (ServerSideNetworkHandler*) netCallback;
		ss->allowIncomingConnections(value);
	}
}

void Minecraft::optionUpdated( const Options::Option* option, float value ) {
#ifndef STANDALONE_SERVER
	if(option == &Options::Option::PIXELS_PER_MILLIMETER) {
		pixelCalcUi.setPixelsPerMillimeter(value * Gui::InvGuiScale);
		pixelCalc.setPixelsPerMillimeter(value);
	}
#endif
}

void Minecraft::optionUpdated( const Options::Option* option, int value ) {
	if (option == &Options::Option::INPUT_MODE) {
		#ifdef WIN32
		setWin32TouchInputEnabled(options.useTouchScreen);
		#endif
		// Prevent a held key, mouse button, or finger from surviving the mode
		// transition and affecting the first frame of the other mode.
		Mouse::reset();
		Keyboard::reset();
		Multitouch::reset();
		_reloadInput();
		gui.onConfigChanged(createConfig(this));
		if (screen == NULL) {
			if (useTouchscreen())
				releaseMouse();
			else
				grabMouse();
		}
	}
	if (option == &Options::Option::GUI_SCALE) {
		setSize(width, height);
	}
	if (option == &Options::Option::DPAD_SIZE && inputHolder) {
		inputHolder->onConfigChanged(createConfig(this));
	}
}
