#ifndef NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__
#define NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__

#include "../Screen.h"
#include "../components/Button.h"
#include "../components/TextBox.h"
#include <string>

class ChatScreen: public Screen
{
public:
	ChatScreen();
	virtual ~ChatScreen();

	void init();
	void removed();
	void setupPositions();

	void render(int xm, int ym, float a);
	void buttonClicked(Button* button);
	void keyPressed(int eventKey);
	bool isMessageInputFocused() const;
	const std::string& messageText() const;
	void setMessageText(const std::string& text);
	void appendImeText(const std::string& text);
	void setImeCompositionText(const std::string& text);
	void commitImeText(const std::string& text);
	void cancelImeComposition();
	void getImeCompositionPosition(int& x, int& y) const;
	bool handleBackEvent(bool isDown);
	bool isPauseScreen();
	bool isInGameScreen();
	bool shouldSleepAfterRender();

private:
	void submitMessage();
	Button* bCancel;
	Button* bSend;
	TextBox messageBox;
	std::string imeCommittedText;
	bool imeCompositionActive;
};

#endif /*NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__*/
