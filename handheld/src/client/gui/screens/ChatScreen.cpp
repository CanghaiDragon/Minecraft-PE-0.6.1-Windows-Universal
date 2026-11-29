#include "ChatScreen.h"
#include "../Gui.h"
#include "../../Minecraft.h"
#include "../../User.h"
#include "../../../locale/I18n.h"
#include "../../../platform/input/Keyboard.h"
#include "../../../network/packet/ChatPacket.h"
#include "../../../network/RakNetInstance.h"

namespace {
size_t utf8PrefixLength(const std::string& text, size_t maxBytes)
{
	size_t end = text.length() < maxBytes ? text.length() : maxBytes;
	while (end > 0 && end < text.length() &&
		(static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
		--end;
	return end;
}
}

ChatScreen::ChatScreen()
	: bCancel(NULL), bSend(NULL), messageBox(20, I18n::get("gui.chat.input")),
	imeCommittedText(), imeCompositionActive(false)
{
}

ChatScreen::~ChatScreen()
{
	delete bCancel;
	delete bSend;
}

void ChatScreen::init() {
	if (minecraft->options.javaUi) {
		bCancel = new Button(21, I18n::get("gui.cancel"));
		bSend = new Button(22, I18n::get("gui.chat.send"));
	} else {
		bCancel = new Touch::TButton(21, I18n::get("gui.cancel"));
		bSend = new Touch::TButton(22, I18n::get("gui.chat.send"));
	}
	buttons.push_back(bCancel);
	buttons.push_back(bSend);
	tabButtons.push_back(bCancel);
	tabButtons.push_back(bSend);
	textBoxes.push_back(&messageBox);
	messageBox.maxLength = ChatPacket::MAX_CHAT_LENGTH;
	messageBox.setFocus(minecraft);
}

void ChatScreen::removed()
{
	cancelImeComposition();
	messageBox.loseFocus(minecraft);
	if (minecraft && minecraft->platform())
		minecraft->platform()->hideKeyboard();
}

void ChatScreen::setupPositions()
{
	const int buttonWidth = width >= 240 ? 64 : 52;
	const int rowY = height - 28;
	bCancel->x = 4;
	bCancel->y = rowY;
	bCancel->width = buttonWidth;
	bCancel->height = 24;
	bSend->x = width - buttonWidth - 4;
	bSend->y = rowY;
	bSend->width = buttonWidth;
	bSend->height = 24;
	messageBox.x = buttonWidth + 12;
	messageBox.y = rowY;
	messageBox.width = width - 2 * buttonWidth - 24;
	if (messageBox.width < 40) messageBox.width = 40;
	messageBox.height = 24;
}

void ChatScreen::render(int xm, int ym, float a)
{
	minecraft->gui.renderChatMessages(height - 28, 10, true, minecraft->font);
	Screen::render(xm, ym, a);
}

void ChatScreen::submitMessage()
{
	cancelImeComposition();
	const std::string message = messageBox.text;
	if (message.empty()) {
		minecraft->setScreen(NULL);
		return;
	}

	if (minecraft->isOnline()) {
		if (minecraft->raknetInstance->isServer()) {
			const std::string playerName = minecraft->user
				? minecraft->user->name : minecraft->options.username;
			const std::string formatted = playerName + ": " + message;
			minecraft->gui.addMessage(formatted);
			ChatPacket packet(formatted, false);
			minecraft->raknetInstance->send(packet);
		} else {
			ChatPacket packet(message, false);
			minecraft->raknetInstance->send(packet);
		}
	} else {
		minecraft->gui.addMessage(message);
	}
	minecraft->setScreen(NULL);
}

void ChatScreen::buttonClicked(Button* button)
{
	if (button == bSend)
		submitMessage();
	else if (button == bCancel)
		minecraft->setScreen(NULL);
}

void ChatScreen::keyPressed(int eventKey)
{
	if (eventKey == Keyboard::KEY_ESCAPE) {
		minecraft->setScreen(NULL);
		return;
	}
	if (eventKey == Keyboard::KEY_RETURN) {
		submitMessage();
		return;
	}
	if (eventKey == Keyboard::KEY_BACKSPACE) {
		if (!messageBox.text.empty()) {
			size_t start = messageBox.text.length() - 1;
			while (start > 0 &&
				(static_cast<unsigned char>(messageBox.text[start]) & 0xc0) == 0x80)
				--start;
			messageBox.text.erase(start);
		}
		return;
	}
	Screen::keyPressed(eventKey);
}

bool ChatScreen::isMessageInputFocused() const
{
	return messageBox.focused;
}

const std::string& ChatScreen::messageText() const
{
	return messageBox.text;
}

void ChatScreen::setMessageText(const std::string& text)
{
	cancelImeComposition();
	const size_t end = utf8PrefixLength(text, messageBox.maxLength);
	messageBox.text.assign(text, 0, end);
}

void ChatScreen::appendImeText(const std::string& text)
{
	if (!messageBox.focused || messageBox.text.length() >= messageBox.maxLength)
		return;
	const size_t available = messageBox.maxLength - messageBox.text.length();
	const size_t appendLength = utf8PrefixLength(text, available);
	messageBox.text.append(text, 0, appendLength);
}

void ChatScreen::setImeCompositionText(const std::string& text)
{
	if (!messageBox.focused)
		return;
	if (!imeCompositionActive) {
		imeCommittedText = messageBox.text;
		imeCompositionActive = true;
	}
	const std::string preview = imeCommittedText + text;
	const size_t end = utf8PrefixLength(preview, messageBox.maxLength);
	messageBox.text.assign(preview, 0, end);
}

void ChatScreen::commitImeText(const std::string& text)
{
	if (!messageBox.focused)
		return;
	if (imeCompositionActive) {
		messageBox.text = imeCommittedText;
		imeCommittedText.clear();
		imeCompositionActive = false;
	}
	appendImeText(text);
}

void ChatScreen::cancelImeComposition()
{
	if (!imeCompositionActive)
		return;
	messageBox.text = imeCommittedText;
	imeCommittedText.clear();
	imeCompositionActive = false;
}

void ChatScreen::getImeCompositionPosition(int& x, int& y) const
{
	x = static_cast<int>((messageBox.x + 2) * Gui::GuiScale);
	y = static_cast<int>((messageBox.y + messageBox.height) * Gui::GuiScale);
}

bool ChatScreen::handleBackEvent(bool isDown)
{
	if (!isDown)
		minecraft->setScreen(NULL);
	return true;
}

bool ChatScreen::isPauseScreen() { return false; }

bool ChatScreen::isInGameScreen() { return false; }

bool ChatScreen::shouldSleepAfterRender() { return false; }
