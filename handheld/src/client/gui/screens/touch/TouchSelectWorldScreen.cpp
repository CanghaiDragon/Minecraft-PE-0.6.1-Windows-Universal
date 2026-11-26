#include "TouchSelectWorldScreen.h"
#include "../StartMenuScreen.h"
#include "../ProgressScreen.h"
#include "../DialogDefinitions.h"
#include "../../Font.h"
#include "../../components/ImageButton.h" //weird!
#include "../../../renderer/Textures.h"
#include "../../../renderer/Tesselator.h"
#include "../../../../world/level/LevelSettings.h"
#include "../../../../AppPlatform.h"
#include "../../../../util/StringUtils.h"
#include "../../../../util/Mth.h"
#include "../../../../platform/input/Mouse.h"
#include "../../../../Performance.h"
#include "../../../../locale/I18n.h"

#include <algorithm>
#include <set>
#include "../SimpleChooseLevelScreen.h"
#include "../../../../platform/input/Keyboard.h"

namespace Touch {

namespace {
const char* kUwpRepositoryUrl =
	"https://github.com/CanghaiDragon/Minecraft-PE-0.6.1-UWP";
const char* kUwpRepositoryLabel = "selectWorld.uwpRepository";
const char* kPe09ConversionNotice = "selectWorld.conversionUnavailable";
const char* kUseUwpConversionNotice = "selectWorld.useUwpConversion";
}

//
// World Selection List
//
TouchWorldSelectionList::TouchWorldSelectionList( Minecraft* minecraft, int width, int height )
:	_height(height),
	hasPickedLevel(false),
	pickedIndex(-1),
	currentTick(0),
	stoppedTick(-1),
	mode(0),
	_newWorldSelected(false),
	RolledSelectionListH(minecraft, width, height, 0, width, 24, height-32, 120)
{
	_renderBottomBorder = false;
	//setRenderSelection(false);
}

int TouchWorldSelectionList::getNumberOfItems() {
	return (int)levels.size() + 1;
}

void TouchWorldSelectionList::selectItem( int item, bool doubleClick ) {
	if (selectedItem < 0)
		return;

	const int delta = item - selectedItem;
	
	if (delta == -1)
		stepLeft();
	if (delta == +1)
		stepRight();
	if (delta == 0 ) {
		if (!hasPickedLevel) {
			hasPickedLevel = true;
			pickedIndex = item;
			if (item < (int)levels.size())
				pickedLevel = levels[item];
		}
	}
}

bool TouchWorldSelectionList::isSelectedItem( int item ) {
	return item == selectedItem;
}

void TouchWorldSelectionList::selectStart(int item, int localX, int localY) {
	if (selectedItem != (int) levels.size() || item != selectedItem)
		return;
	_newWorldSelected = true;
}

void TouchWorldSelectionList::selectCancel() {
	_newWorldSelected = false;
}

void TouchWorldSelectionList::renderItem( int i, int x, int y, int h, Tesselator& t ) {
	int centerx = x + itemWidth/2;
	float a0 = Mth::Max(1.1f - std::abs( width / 2 - centerx ) * 0.0055f, 0.2f);
	if (a0 > 1) a0 = 1;
	int textColor =  (int)(255.0f * a0) * 0x010101;
	int textColor2 = (int)(140.0f * a0) * 0x010101;
	const int TX = centerx - itemWidth / 2 + 5;
	const int TY = y + 44; //@kindle-res:42

	if (i < (int)levels.size()) {
		// Draw the worlds
		StringVector v = _descriptions[i];
		drawString(minecraft->font, v[0].c_str(), TX, TY +  0, textColor);
		drawString(minecraft->font, v[1].c_str(), TX, TY + 10, textColor2);
		drawString(minecraft->font, v[2].c_str(), TX, TY + 20, textColor2);
		drawString(minecraft->font, v[3].c_str(), TX, TY + 30, textColor2);

		minecraft->textures->loadAndBindTexture(_imageNames[i]);
		t.color(0.3f, 1.0f, 0.2f);

		//float x0 = (float)x;
		//float x1 = (float)x + (float)itemWidth;

		const float IY = (float)y - 8; // @kindle-res: -3
		t.begin();
			t.color(textColor);
			t.vertexUV((float)(centerx-32), IY,      blitOffset, 0, 0.125f);
			t.vertexUV((float)(centerx-32), IY + 48, blitOffset, 0, 0.875f); //@kindle-res: +44
			t.vertexUV((float)(centerx+32), IY + 48, blitOffset, 1, 0.875f); //@kindle-res: +44
			t.vertexUV((float)(centerx+32), IY,      blitOffset, 1, 0.125f);
		t.draw();
	} else {
		// Draw the "Create new world" icon
		drawCenteredString(minecraft->font, I18n::get("selectWorld.create"), centerx, TY +  12, textColor);

		minecraft->textures->loadAndBindTexture("gui/touchgui.png");

		const bool selected = _newWorldSelected;

		const float W = 54.0f;
		const float H = 54.0f;
		const float IY = (float)y;
		const float u0 = (168.0f    ) / 256.0f;
		const float u1 = (168.0f + W) / 256.0f;
		float v0 = (32.0f     ) / 256.0f;
		float v1 = (32.0f  + H) / 256.0f;
		if (selected) {
			v0 += H / 256.0f;
			v1 += H / 256.0f;
		}

		t.begin();
		t.color(textColor);
		t.vertexUV((float)centerx - W*0.5f, IY,     blitOffset, u0, v0);
		t.vertexUV((float)centerx - W*0.5f, IY + H, blitOffset, u0, v1);
		t.vertexUV((float)centerx + W*0.5f, IY + H, blitOffset, u1, v1);
		t.vertexUV((float)centerx + W*0.5f, IY,     blitOffset, u1, v0);
		t.draw();
	}
}

void TouchWorldSelectionList::stepLeft() {
	if (selectedItem > 0) {
		int xoffset = (int)(xo - ((float)(selectedItem * itemWidth) + ((float)(itemWidth-width)) * 0.5f));
		td.start = xo;
		td.stop = xo - itemWidth - xoffset;
		td.cur = 0;
		td.dur = 8;
		mode = 1;
		tweenInited();
	}
}

void TouchWorldSelectionList::stepRight() {
	if (selectedItem >= 0 && selectedItem < getNumberOfItems()-1) {
		int xoffset = (int)(xo - ((float)(selectedItem * itemWidth) + ((float)(itemWidth-width)) * 0.5f));
		td.start = xo;
		td.stop = xo + itemWidth - xoffset;
		td.cur = 0;
		td.dur = 8;
		mode = 1;
		tweenInited();
	}
}

void TouchWorldSelectionList::commit() {
	for (unsigned int i = 0; i < levels.size(); ++i) {
		LevelSummary& level = levels[i];

		std::stringstream ss;
		ss << level.name << "/preview.png";
		TextureId id = Textures::InvalidId;//minecraft->textures->loadTexture(ss.str(), false);

		if (id != Textures::InvalidId) {
			_imageNames.push_back( ss.str() );
		} else {
			_imageNames.push_back("gui/default_world.png");
		}

		StringVector lines;
		lines.push_back(levels[i].name);
		lines.push_back(minecraft->platform()->getDateString(levels[i].lastPlayed));
		lines.push_back(levels[i].id);
		lines.push_back(I18n::get(level.gameType == GameType::Survival ?
			"selectWorld.gameMode.survival" : "selectWorld.gameMode.creative"));
		_descriptions.push_back(lines);

		selectedItem = 0;
	}
}

static float quadraticInOut(float t, float dur, float start, float stop) {
	const float delta = stop - start;
	const float T = (t / dur) * 2.0f;
	if (T < 1) return 0.5f*delta*T*T + start;
	return -0.5f*delta * ((T-1)*(T-3) - 1) + start;
}

void TouchWorldSelectionList::tick()
{
	RolledSelectionListH::tick();

	++currentTick;

	if (Mouse::isButtonDown(MouseAction::ACTION_LEFT) || dragState == 0)
		return;

	// Handle the tween (when in "mode 1")
	selectedItem = -1; 
	if (mode == 1) {
		if (++td.cur == td.dur) {
			mode = 0;
			xInertia = 0;
			xoo = xo = td.stop;
			selectedItem = getItemAtPosition(width/2, height/2);
		} else {
			tweenInited();
		}
		return;
	}

	// It's still going fast, let it run
	float speed = Mth::abs(xInertia);
	bool slowEnoughToBeBothered = speed < 5.0f;
	if (!slowEnoughToBeBothered) {
		xInertia = xInertia * .9f;
		return;
	}

	xInertia *= 0.8f;

	if (speed < 1 && dragState < 0) {
		const int offsetx = (width-itemWidth) / 2;
		const float pxo = xo + offsetx;
		int index = getItemAtXPositionRaw((int)(pxo - 10*xInertia));
		int indexPos = index*itemWidth;

		// Pick closest
		float diff = (float)indexPos - pxo;
		if (diff < -itemWidth/2) {
			diff += itemWidth;
			index++;
			//indexPos += itemWidth;
		}
		if (Mth::abs(diff) < 1 && speed < 0.1f) {
			selectedItem = getItemAtPosition(width/2, height/2);
			return;
		}

		td.start = xo;
		td.stop = xo + diff;
		td.cur = 0;
		td.dur = (float) Mth::Min(7, 1 + (int)(Mth::abs(diff) * 0.25f));
		mode = 1;
		//LOGI("inited-t %d\n", dragState);
		tweenInited();
	}
}

float TouchWorldSelectionList::getPos( float alpha )
{
	if (mode != 1) return RolledSelectionListH::getPos(alpha);

	float x0 = quadraticInOut(td.cur, td.dur, td.start, td.stop);
	float x1 = quadraticInOut(td.cur+1, td.dur, td.start, td.stop);
	return x0 + (x1-x0)*alpha;
}

bool TouchWorldSelectionList::capXPosition() {
	bool capped = RolledSelectionListH::capXPosition();
	if (capped) mode = 0;
	return capped;
}

void TouchWorldSelectionList::tweenInited() {
	float x0 = quadraticInOut(td.cur,   td.dur, td.start, td.stop);
	float x1 = quadraticInOut(td.cur+1, td.dur, td.start, td.stop);
	_xinertia = 0;
	xInertia = x0-x1; // yes, it's all backwards and messed up..
}

//
// Select World Screen
//
SelectWorldScreen::SelectWorldScreen()
:	bEdit   (1, I18n::get("gui.edit")),
	bCreate (2, I18n::get("selectWorld.create")),
	bBack   (3, I18n::get("gui.back")),
	bHeader (0, I18n::get("selectWorld.title")),
	bWorldView(4, ""),
	worldsList(NULL),
	_hasStartedLevel(false),
	_state(_STATE_DEFAULT)
{
	bEdit.active = false;

	// Create new, and Back button
/*
	def.src.y = 26; // @  0, 26
	def.src.w = def.w = 66; // 66, 26 size
	bBack.setImageDef(def, true);
	bCreate.setImageDef(def, true);
*/
}

SelectWorldScreen::~SelectWorldScreen()
{
	delete worldsList;
}

void SelectWorldScreen::init()
{
	worldsList = new TouchWorldSelectionList(minecraft, width, height);
	loadLevelSource();
	worldsList->commit();

	buttons.push_back(&bEdit);
	buttons.push_back(&bCreate);
	buttons.push_back(&bBack);
	buttons.push_back(&bHeader);

	_mouseHasBeenUp = !Mouse::getButtonState(MouseAction::ACTION_LEFT);

	tabButtons.push_back(&bWorldView);
	tabButtons.push_back(&bEdit);
	tabButtons.push_back(&bCreate);
	tabButtons.push_back(&bBack);
}

void SelectWorldScreen::setupPositions() {
	//#ifdef ANDROID
	bCreate.y =	0;
	bBack.y   = 0;
	bHeader.y = 0;
	bEdit.y = height - 30;

	// Center buttons
	bEdit.x     = (width - bEdit.width) / 2;
	bCreate.x   = width - bCreate.width;//width / 2					- bCreate.w / 2;
	bBack.x     = 0;//width / 2 + 4 + bCreate.w - bBack.w / 2;
	bHeader.x   = bBack.width;
	bHeader.width   = width - (bBack.width + bCreate.width);
	bHeader.height   = bCreate.height;
}

void SelectWorldScreen::buttonClicked(Button* button)
{
	if (button->id == bCreate.id) {
		if (_state == _STATE_DEFAULT && !_hasStartedLevel) {
			minecraft->platform()->createUserInput(DialogDefinitions::DIALOG_CREATE_NEW_WORLD);
			_state = _STATE_CREATEWORLD;
		}
	}
	if (button->id == bEdit.id) {
		if (isIndexValid(worldsList->selectedItem)) {
			LevelSummary level = worldsList->levels[worldsList->selectedItem];
			LOGI("level: %s, %s\n", level.id.c_str(), level.name.c_str());
			minecraft->setScreen( new TouchEditWorldScreen(level) );
		}
	}
	if (button->id == bBack.id) {
		minecraft->cancelLocateMultiplayer();
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
	}
	if (button->id == bWorldView.id) {
		// Try to "click" the item in the middle
		worldsList->selectItem( worldsList->getItemAtPosition(width/2, height/2), false );
	}
}

bool SelectWorldScreen::handleBackEvent(bool isDown)
{
	if (!isDown)
	{
		minecraft->cancelLocateMultiplayer();
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
	}
	return true;
}

bool SelectWorldScreen::isIndexValid( int index )
{
	return worldsList && index >= 0 && index < worldsList->getNumberOfItems() - 1;
}

static char ILLEGAL_FILE_CHARACTERS[] = {
	'/', '\n', '\r', '\t', '\0', '\f', '`', '?', '*', '\\', '<', '>', '|', '\"', ':'
};

void SelectWorldScreen::tick()
{
	if (_state == _STATE_CREATEWORLD) {
		#if defined(RPI)
			std::string levelId = getUniqueLevelName("perf");
			//int seed = Util::hashCode("/r/Minecraft");
			LevelSettings settings(getEpochTimeS(), GameType::Creative);
			minecraft->selectLevel(levelId, levelId, settings);
			if (minecraft->legacyStorageRejected())
				return;
			minecraft->hostMultiplayer();
			minecraft->setScreen(new ProgressScreen());
			_hasStartedLevel = true;
		#elif defined(WIN32) || defined(MACOS) || defined(LINUX)
			std::string name = getUniqueLevelName("world");
			minecraft->setScreen(new SimpleChooseLevelScreen(name));
		#else
			int status = minecraft->platform()->getUserInputStatus();
            //LOGI("Status is: %d\n", status);
			if (status > -1) {
				if (status == 1) {
					StringVector sv = minecraft->platform()->getUserInput();
					
					// Read the level name.
					// 1) Trim name 2) Remove all bad chars 3) Append '-' chars 'til the name is unique
					std::string levelName = Util::stringTrim(sv[0]);
					std::string levelId = levelName;

					for (int i = 0; i < sizeof(ILLEGAL_FILE_CHARACTERS) / sizeof(char); ++i)
						levelId = Util::stringReplace(levelId, std::string(1, ILLEGAL_FILE_CHARACTERS[i]), "");
                    if ((int)levelId.length() == 0) {
                        levelId = "no_name";
                    }
					levelId = getUniqueLevelName(levelId);

					// Read the seed
					int seed = getEpochTimeS();
					if (sv.size() >= 2) {
						std::string seedString = Util::stringTrim(sv[1]);
						if (seedString.length() > 0) {
							int tmpSeed;
							// Try to read it as an integer
							if (sscanf(seedString.c_str(), "%d", &tmpSeed) > 0) {
								seed = tmpSeed;
							} // Hash the "seed"
							else {
								seed = Util::hashCode(seedString);
							}
						}
					}
					// Read the game mode
					bool isCreative = true;
					if (sv.size() >= 3 && sv[2] == "survival")
						isCreative = false;

					// Read the world type (old / infinite)
					int worldType = WorldType::Old;
					if (sv.size() >= 4 && sv[3] == "infinite")
						worldType = WorldType::Infinite;
		else if (sv.size() >= 4 && sv[3] == "alpha")
			worldType = WorldType::Alpha;

					// Start a new level with the given name and seed
					LOGI("Creating a level with id '%s', name '%s' and seed '%d'\n", levelId.c_str(), levelName.c_str(), seed);
					LevelSettings settings(seed, isCreative? GameType::Creative : GameType::Survival, worldType);
					minecraft->selectLevel(levelId, levelName, settings);
					if (minecraft->legacyStorageRejected())
						return;
					minecraft->hostMultiplayer();
					minecraft->setScreen(new ProgressScreen());
					_hasStartedLevel = true;
				}
				_state = _STATE_DEFAULT;
				// Reset the world list
				worldsList->hasPickedLevel = false;
				worldsList->pickedIndex = -1;
			}
		#endif

		worldsList->hasPickedLevel = false;
		return;
	}

	worldsList->tick();

	if (worldsList->hasPickedLevel) {
		if (worldsList->pickedIndex == worldsList->levels.size()) {
			worldsList->hasPickedLevel = false;
			minecraft->platform()->createUserInput(DialogDefinitions::DIALOG_CREATE_NEW_WORLD);
			_state = _STATE_CREATEWORLD;
		} else {
			minecraft->selectLevel(worldsList->pickedLevel.id, worldsList->pickedLevel.name, LevelSettings::None());
			if (minecraft->legacyStorageRejected())
				return;
			minecraft->hostMultiplayer();
			minecraft->setScreen(new ProgressScreen());
			_hasStartedLevel = true;
			return;
		}
	}

	// copy the currently selected item
	LevelSummary selectedWorld;
	//bool hasSelection = false;
	if (isIndexValid(worldsList->selectedItem))
	{
		selectedWorld = worldsList->levels[worldsList->selectedItem];
		//hasSelection = true;
	}

	bEdit.active = isIndexValid(worldsList->selectedItem);
}

void SelectWorldScreen::render( int xm, int ym, float a )
{
	//Performance::watches.get("sws-full").start();
	//Performance::watches.get("sws-renderbg").start();
	renderBackground();
	//Performance::watches.get("sws-renderbg").stop();
	//Performance::watches.get("sws-worlds").start();

	worldsList->setComponentSelected(bWorldView.selected);

	if (_mouseHasBeenUp)
		worldsList->render(xm, ym, a);
	else {
		worldsList->render(0, 0, a);
		_mouseHasBeenUp = !Mouse::getButtonState(MouseAction::ACTION_LEFT);
	}

	//Performance::watches.get("sws-worlds").stop();
	//Performance::watches.get("sws-screen").start();
	Screen::render(xm, ym, a);
	//Performance::watches.get("sws-screen").stop();

	//minecraft->textures->loadAndBindTexture("gui/selectworld/trash.png");

	//Performance::watches.get("sws-string").start();
	//Performance::watches.get("sws-string").stop();

	//Performance::watches.get("sws-full").stop();
	//Performance::watches.printEvery(128);
}

void SelectWorldScreen::mouseScrolled(int x, int y, int delta)
{
	(void)x;
	(void)y;
	if (worldsList == NULL || delta == 0)
		return;

	// PE world selection is a horizontal carousel. Use the same animated
	// one-step movement as the left/right controls for a desktop wheel.
	if (delta > 0)
		worldsList->stepLeft();
	else
		worldsList->stepRight();
}

void SelectWorldScreen::loadLevelSource()
{
	LevelStorageSource* levelSource = minecraft->getLevelSource();
	levelSource->getLevelList(levels);
	std::sort(levels.begin(), levels.end());

	for (unsigned int i = 0; i < levels.size(); ++i) {
		if (levels[i].id != LevelStorageSource::TempLevelId)
			worldsList->levels.push_back( levels[i] );
	}
}


std::string SelectWorldScreen::getUniqueLevelName( const std::string& level )
{
	std::set<std::string> Set;
	for (unsigned int i = 0; i < levels.size(); ++i)
		Set.insert(levels[i].id);

	std::string s = level;
	while ( Set.find(s) != Set.end() )
		s += "-";
	return s;
}

bool SelectWorldScreen::isInGameScreen() { return true;  }

void SelectWorldScreen::keyPressed( int eventKey )
{
	if (bWorldView.selected) {
		if (eventKey == minecraft->options.keyLeft.key)
			worldsList->stepLeft();
		if (eventKey == minecraft->options.keyRight.key)
			worldsList->stepRight();
	}

	Screen::keyPressed(eventKey);
}

//
// Delete World Screen
//
TouchDeleteWorldScreen::TouchDeleteWorldScreen(const LevelSummary& level)
:	ConfirmScreen(NULL, I18n::get("selectWorld.deleteQuestion"),
						"'" + level.name + "' " + I18n::get("selectWorld.deleteWarning"),
						I18n::get("selectWorld.deleteButton"), I18n::get("gui.cancel"), 0),
	_level(level)
{
	tabButtonIndex = 1;
}

void TouchDeleteWorldScreen::postResult( bool isOk )
{
	if (isOk) {
		LevelStorageSource* storageSource = minecraft->getLevelSource();
		storageSource->deleteLevel(_level.id);
	}
	minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
}

TouchEditWorldScreen::TouchEditWorldScreen(const LevelSummary& level)
:   _level(level),
	levelNameBox(new TextBox(4, I18n::get("selectWorld.enterName"))),
	bApply(new TButton(5, I18n::get("gui.done"))),
	bDelete(1, I18n::get("selectWorld.deleteButton")),
	bConvert(2, I18n::get("selectWorld.convert")),
	bUpgrade(6, I18n::get("selectWorld.upgrade")),
	bBack(3, I18n::get("gui.back")),
	bHeader(0, I18n::get("selectWorld.editTitle")),
	_convertible(false),
	_finiteUpgradeable(false)
{
}

TouchEditWorldScreen::~TouchEditWorldScreen()
{
	delete levelNameBox;
	delete bApply;
}

void TouchEditWorldScreen::init()
{
	LevelStorageSource* storageSource = minecraft->getLevelSource();
	_convertible = storageSource != NULL &&
		storageSource->isConvertible(_level.id);
	_finiteUpgradeable = storageSource != NULL &&
		storageSource->canConvertFiniteLevelToInfinite(_level.id);
	levelNameBox->text = _level.name;

	buttons.push_back(&bBack);
	buttons.push_back(&bHeader);
	buttons.push_back(bApply);
	buttons.push_back(&bDelete);
	if (_convertible)
		buttons.push_back(&bConvert);
	if (_finiteUpgradeable)
		buttons.push_back(&bUpgrade);

	tabButtons.push_back(&bDelete);
	if (_convertible)
		tabButtons.push_back(&bConvert);
	if (_finiteUpgradeable)
		tabButtons.push_back(&bUpgrade);
	tabButtons.push_back(bApply);
	tabButtons.push_back(&bBack);
	textBoxes.push_back(levelNameBox);
}

void TouchEditWorldScreen::setupPositions()
{
	bBack.x = 0;
	bBack.y = 0;
	bHeader.x = bBack.width;
	bHeader.y = 0;
	bHeader.width = width - bBack.width;
	bHeader.height = bBack.height;

	const int buttonWidth = (width / 2) - 16;
	const int buttonHeight = 36;
	// Keep Apply at the native touch-button width instead of stretching it
	// across the remaining half of the name row.
	const int applyWidth = 66;
	const int nameRowGap = 8;
	const int nameRowWidth = buttonWidth + applyWidth + nameRowGap;
	const int nameRowX = (width - nameRowWidth) / 2;
	const int nameRowY = bHeader.height + 8;
	levelNameBox->x = nameRowX;
	levelNameBox->y = nameRowY;
	levelNameBox->width = buttonWidth;
	levelNameBox->height = 22;
	bApply->x = nameRowX + buttonWidth + nameRowGap;
	bApply->y = nameRowY;
	bApply->width = applyWidth;
	// Match the text box height so the two controls line up as one row.
	bApply->height = levelNameBox->height;

	bDelete.width = buttonWidth;
	bDelete.height = buttonHeight;
	bConvert.width = buttonWidth;
	bConvert.height = buttonHeight;
	bUpgrade.width = buttonWidth;
	bUpgrade.height = buttonHeight;
	const int actionCount = 1 + (_convertible ? 1 : 0) +
		(_finiteUpgradeable ? 1 : 0);
	const int gap = 4;
	const int totalHeight = actionCount * buttonHeight +
		(actionCount - 1) * gap;
	const int actionX = (width - buttonWidth) / 2;
	int actionTop = height / 2 - totalHeight / 2;
	const int minimumActionTop = nameRowY + levelNameBox->height + 12;
	if (actionTop < minimumActionTop)
		actionTop = minimumActionTop;

	bDelete.x = actionX;
	bDelete.y = actionTop;
	int nextActionY = actionTop + buttonHeight + gap;
	if (_convertible) {
		bConvert.x = actionX;
		bConvert.y = nextActionY;
		nextActionY += buttonHeight + gap;
	}
	if (_finiteUpgradeable) {
		bUpgrade.x = actionX;
		bUpgrade.y = nextActionY;
	}
}

void TouchEditWorldScreen::tick()
{
	levelNameBox->tick(minecraft);
}

void TouchEditWorldScreen::render(int xm, int ym, float a)
{
	renderBackground();
	const int linkY = height - Font::DefaultLineHeight - 4;
	const int useUwpY = linkY - Font::DefaultLineHeight - 2;
	drawCenteredString(font, I18n::get(kPe09ConversionNotice), width / 2,
		useUwpY - Font::DefaultLineHeight - 2, 0xffaaaaaa);
	drawCenteredString(font, I18n::get(kUseUwpConversionNotice), width / 2, useUwpY,
		0xffaaaaaa);
	drawCenteredString(font, I18n::get(kUwpRepositoryLabel), width / 2, linkY,
		0xffcccccc);
	super::render(xm, ym, a);
}

void TouchEditWorldScreen::buttonClicked(Button* button)
{
	if (button == &bDelete)
		minecraft->setScreen(new TouchDeleteWorldScreen(_level));
	else if (button == &bConvert)
		minecraft->openLegacyWorldConversionScreen(_level.id);
	else if (button == &bUpgrade)
		minecraft->openFiniteWorldUpgradeScreen(_level.id);
	else if (button == bApply) {
		std::string newName = Util::stringTrim(levelNameBox->text);
		if (!newName.empty()) {
			minecraft->getLevelSource()->renameLevel(_level.id, newName);
			// renameLevel may also change the folder id; rebuild the list before
			// the editor can issue another action using the old id.
			minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
		}
	}
	else if (button == &bBack)
		minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
}

void TouchEditWorldScreen::mouseClicked(int x, int y, int buttonNum)
{
	const int linkY = height - Font::DefaultLineHeight - 4;
	const std::string linkLabel = I18n::get(kUwpRepositoryLabel);
	const int linkWidth = font->width(linkLabel);
	if (buttonNum == MouseAction::ACTION_LEFT &&
		x >= (width - linkWidth) / 2 && x < (width + linkWidth) / 2 &&
		y >= linkY && y < linkY + Font::DefaultLineHeight) {
		minecraft->platform()->openUrl(kUwpRepositoryUrl);
		return;
	}
	super::mouseClicked(x, y, buttonNum);
}

bool TouchEditWorldScreen::handleBackEvent(bool isDown)
{
	if (!isDown)
		minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
	return true;
}

void TouchEditWorldScreen::keyPressed(int eventKey)
{
	if (eventKey == Keyboard::KEY_ESCAPE) {
		minecraft->screenChooser.setScreen(SCREEN_SELECTWORLD);
		return;
	}
	super::keyPressed(eventKey);
}

};
