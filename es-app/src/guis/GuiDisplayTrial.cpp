#include "guis/GuiDisplayTrial.h"

#include "ApiSystem.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"

static const int CHECK_TIME = 1000; // ms between two looks at whether it still waits for an answer

static std::function<void()> answer(Window* window, std::pair<std::string, int> (ApiSystem::*command)())
{
	return [window, command]
	{
		const auto result = (ApiSystem::getInstance()->*command)();
		if (result.second != 0)
			window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
	};
}

void GuiDisplayTrial::openIfNeeded(Window* window)
{
	const std::string display = ApiSystem::getInstance()->getPendingSystemDisplay();
	if (!display.empty())
		window->pushGui(new GuiDisplayTrial(window, display));
}

GuiDisplayTrial::GuiDisplayTrial(Window* window, const std::string& display)
	: GuiMsgBox(window, _("KEEP THIS VIDEO OUTPUT AND MODE?") + "\n" + display + "\n\n" + _("Without an answer, the previous one comes back in a few seconds."),
		_("KEEP"), answer(window, &ApiSystem::confirmSystemDisplay), _("REVERT"), answer(window, &ApiSystem::revertSystemDisplay), ICON_QUESTION)
{
	setDefaultButton(1); // (a stray press must not keep a mode that nobody saw)
}

void GuiDisplayTrial::update(int deltaTime)
{
	GuiMsgBox::update(deltaTime);

	mSinceCheck += deltaTime;
	if (mSinceCheck < CHECK_TIME)
		return;

	mSinceCheck = 0;
	if (ApiSystem::getInstance()->getPendingSystemDisplay().empty())
		delete this;
}

void GuiDisplayTrial::render(const Transform4x4f& parentTrans)
{
	Renderer::setMatrix(parentTrans);
	Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), ThemeData::getMenuTheme()->getPageColor());

	GuiMsgBox::render(parentTrans);
}
