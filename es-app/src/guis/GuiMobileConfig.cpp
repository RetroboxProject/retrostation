#include "guis/GuiMobileConfig.h"

#include "views/MainTabs.h"
#include "components/TextComponent.h"
#include "guis/GuiMsgBox.h"
#include "renderers/Renderer.h"
#include "utils/Platform.h"
#include "utils/StringUtil.h"
#include "Log.h"
#include "LocaleES.h"
#include "Sound.h"
#include "ThemeData.h"
#include "Window.h"

#include <qrcodegen/qrcodegen.hpp>

#include <algorithm>
#include <cmath>

bool GuiMobileConfig::isAvailable()
{
	return MobileConfigServer::isAvailable();
}

void GuiMobileConfig::show(Window* window)
{
	const std::string address = Utils::Platform::queryIPAddress();
	if (address.empty())
	{
		window->pushGui(new GuiMsgBox(window, _("YOU ARE NOT CONNECTED TO A NETWORK"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		return;
	}

	std::unique_ptr<MobileConfigServer> server(new MobileConfigServer(window));
	const std::string wrong = server->start(address);
	if (!wrong.empty())
	{
		LOG(LogWarning) << "GuiMobileConfig: " << wrong;
		window->pushGui(new GuiMsgBox(window, _("THE PAGE COULD NOT START") + "\r\n" + wrong, _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		return;
	}

	window->pushGui(new GuiMobileConfig(window, std::move(server)));
}

GuiMobileConfig::GuiMobileConfig(Window* window, std::unique_ptr<MobileConfigServer> server)
	: GuiComponent(window), mServer(std::move(server)), mCodeSize(0)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mStatus = _("Waiting for your phone...");
	mServer->setOnApplied([this](int changed)
	{
		mStatus = changed > 0 ? _("Applied") + " (" + std::to_string(changed) + ")" : _("There is nothing to apply.");
	});

	buildCode();
}

void GuiMobileConfig::buildCode()
{
	try
	{
		const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(mServer->url().c_str(), qrcodegen::QrCode::Ecc::LOW);
		mCodeSize = code.getSize();
		mModules.assign((size_t)mCodeSize * mCodeSize, false);
		for (int y = 0; y < mCodeSize; y++)
			for (int x = 0; x < mCodeSize; x++)
				mModules[(size_t)y * mCodeSize + x] = code.getModule(x, y);
	}
	catch (std::exception& e)
	{
		LOG(LogWarning) << "GuiMobileConfig: the code was not made: " << e.what();
		mCodeSize = 0;
	}
}

bool GuiMobileConfig::input(InputConfig* config, Input input)
{
	if (input.value != 0 && (config->isMappedTo(BUTTON_BACK, input) || config->isMappedTo(BUTTON_OK, input)))
	{
		Sound::navigation(Sound::Nav::Back);

		// (the server stops with this screen: the page does not load any more)
		delete this;
		return true;
	}

	// nothing else is for the screens below
	return input.value != 0 || GuiComponent::input(config, input);
}

void GuiMobileConfig::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	drawViewBackground(mSize.x(), mSize.y());

	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();
	const unsigned int color = theme->Text.color;
	const std::string fontPath = theme->Text.font->getPath();

	auto titleFont = Font::get((int)(H * 0.042f), fontPath);
	auto textFont = Font::get((int)(H * 0.03f), fontPath);
	auto smallFont = Font::get((int)(H * 0.022f), fontPath);

	TextComponent title(mWindow, _("CONFIGURE FROM YOUR PHONE"), titleFont, color, ALIGN_CENTER);
	title.setPosition(0, H * 0.085f);
	title.setSize(W, H * 0.06f);
	title.setVerticalAlignment(ALIGN_CENTER);
	title.render(trans);

	TextComponent hint(mWindow, _("Scan the code with your phone, connected to the same network as this one."), textFont, faintText(0xC0), ALIGN_CENTER);
	hint.setPosition(W * 0.1f, H * 0.15f);
	hint.setSize(W * 0.8f, 0);
	hint.render(trans);

	// the code, black on white with its quiet border, so every phone reads it
	if (mCodeSize > 0)
	{
		const int border = 4;
		const float side = H * 0.5f;
		const float module = std::floor(side / (mCodeSize + 2 * border));
		const float size = module * (mCodeSize + 2 * border);
		const float x0 = (W - size) / 2, y0 = H * 0.27f;

		Renderer::setMatrix(trans);
		Renderer::drawRect(x0, y0, size, size, 0xFFFFFFFF);

		for (int y = 0; y < mCodeSize; y++)
		{
			// the dark modules of a row, in runs
			int x = 0;
			while (x < mCodeSize)
			{
				if (!mModules[(size_t)y * mCodeSize + x])
				{
					x++;
					continue;
				}

				int end = x;
				while (end < mCodeSize && mModules[(size_t)y * mCodeSize + end])
					end++;

				Renderer::drawRect(x0 + (border + x) * module, y0 + (border + y) * module, (end - x) * module, module, 0x000000FF);
				x = end;
			}
		}
	}

	TextComponent status(mWindow, mStatus, textFont, color, ALIGN_CENTER);
	status.setPosition(0, H * 0.80f);
	status.setSize(W, H * 0.05f);
	status.setVerticalAlignment(ALIGN_CENTER);
	status.render(trans);

	// (the address without its token, for who types it: the token is in the code)
	std::string shown = mServer->url();
	const size_t token = shown.find("?t=");
	if (token != std::string::npos)
		shown = shown.substr(0, token);

	TextComponent address(mWindow, shown, smallFont, faintText(0x90), ALIGN_CENTER);
	address.setPosition(0, H * 0.855f);
	address.setSize(W, H * 0.04f);
	address.setVerticalAlignment(ALIGN_CENTER);
	address.render(trans);
}

std::vector<HelpPrompt> GuiMobileConfig::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}
