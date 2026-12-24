#include "components/HelpComponent.h"

#include "components/ButtonGlyph.h"
#include "components/ComponentGrid.h"
#include "components/TextComponent.h"
#include "utils/StringUtil.h"
#include "Log.h"
#include "Settings.h"
#include "InputConfig.h"
#include "LocaleES.h"

// space between [icon] and [text] (px)
#define ICON_TEXT_SPACING Renderer::getScreenWidth() * 0.0042f

// space between [text] and next [icon] (px)
#define ENTRY_SPACING (ICON_TEXT_SPACING * 2.0f)

HelpComponent::HelpComponent(Window* window) : GuiComponent(window)
{
	mHotItem = -1;
}

void HelpComponent::clearPrompts()
{
	mPrompts.clear();
	mChanged = true;
}

void HelpComponent::setPrompts(const std::vector<HelpPrompt>& prompts)
{
	mPrompts = prompts;
	mChanged = true;
}

void HelpComponent::setStyle(const HelpStyle& style)
{
	mStyle = style;
	mChanged = true;
}

void HelpComponent::updateGrid()
{
	if (!mChanged)
		return;

	mChanged = false;

	// (the first ones are set before there is a screen, and so a font)
	if (!Settings::getInstance()->getBool("ShowHelpPrompts") || mPrompts.empty() || mStyle.font == nullptr)
	{
		mGrid.reset();
		return;
	}

	std::shared_ptr<Font>& font = mStyle.font;
	const std::shared_ptr<ComponentGrid> previous = mGrid; // (what both have is not loaded again)

	// [icon] [spacer1] [text] [spacer2]

	std::vector<std::pair<std::shared_ptr<ButtonGlyph>, std::shared_ptr<TextComponent>>> items;

	int maxWidth = Renderer::getScreenWidth() - ENTRY_SPACING;
	
	if (Settings::DrawClock())
	{
		std::string clockBuf;
		if (Settings::ClockMode12())
			clockBuf = Settings::getInstance()->getBool("ClockSeconds") ? "__00:00:00_AM_" : "__00:00_AM_";
		else
			clockBuf = Settings::getInstance()->getBool("ClockSeconds") ? "__00:00:00_" : "__00:00_";

		auto size = mStyle.font->sizeText(clockBuf);
		maxWidth = Renderer::getScreenWidth() - size.x();
	}

	bool is43screen = Renderer::getScreenProportion() < 1.4;

	float width = 0;
	const float letters = Math::round(font->getLetterHeight() * 1.25f); // (what the position of the themes is for)
	const float height = Math::round(font->getLetterHeight() * 1.5f);
	for (auto it = mPrompts.cbegin(); it != mPrompts.cend(); it++)
	{
		const std::string glyph = ButtonGlyph::ofButton(InputConfig::buttonLabel(it->first));
		if (glyph.empty())
		{
			LOG(LogError) << "Unknown help icon \"" << it->first << "\"!";
			continue;
		}

		auto icon = std::make_shared<ButtonGlyph>(mWindow, glyph, height, mStyle.iconColor, &mStyle);

		std::string text = Utils::String::toUpper(it->second);
		
		if (is43screen)
		{
			// Remove splitted help for 4:3 screens
			auto split = text.find("/");
			if (split != std::string::npos)
				text = text.substr(0, split);

			split = text.find("(");
			if (split != std::string::npos)
				text = text.substr(0, split);
		}

		auto lbl = std::make_shared<TextComponent>(mWindow, text, font, mStyle.textColor, EsLocale::isRTL() ? Alignment::ALIGN_RIGHT : Alignment::ALIGN_LEFT);
		
		width += icon->getSize().x() + lbl->getSize().x() + ICON_TEXT_SPACING + ENTRY_SPACING;
		if (width >= maxWidth)
			break;

		if (mStyle.glowSize)
		{
			lbl->setGlowSize(mStyle.glowSize);
			lbl->setGlowColor(mStyle.glowColor);
			lbl->setGlowOffset(mStyle.glowOffset.x(), mStyle.glowOffset.y());
		}

		items.push_back({ icon, lbl });
	}

	mGrid = std::make_shared<ComponentGrid>(mWindow, Vector2i(items.size() * 4, 1));
	mGrid->setSize(width, height);
	for (unsigned int i = 0; i < items.size(); i++)
	{
		int n = i;
		if(EsLocale::isRTL()) {
		  n = items.size()-1-i;
		}
		auto item = items.at(n);

		const int col = i * 4;

		if(EsLocale::isRTL()) {
		  mGrid->setColWidthPerc(col, item.second->getSize().x() / width);
		  mGrid->setColWidthPerc(col + 1, ENTRY_SPACING / width);
		  mGrid->setColWidthPerc(col + 2, item.first->getSize().x() / width);
		  mGrid->setColWidthPerc(col + 3, ICON_TEXT_SPACING / width);
		  mGrid->setEntry(item.first, Vector2i(col + 2, 0), false, false);
		  mGrid->setEntry(item.second, Vector2i(col, 0), false, false);
		} else {
		  mGrid->setColWidthPerc(col, item.first->getSize().x() / width);
		  mGrid->setColWidthPerc(col + 1, ICON_TEXT_SPACING / width);
		  mGrid->setColWidthPerc(col + 2, item.second->getSize().x() / width);
		  mGrid->setColWidthPerc(col + 3, ENTRY_SPACING / width);
		  mGrid->setEntry(item.first, Vector2i(col, 0), false, false);
		  mGrid->setEntry(item.second, Vector2i(col + 2, 0), false, false);
		}
	}

	mGrid->setPosition(Vector3f(mStyle.position.x(), mStyle.position.y() - (height - letters) * (0.5f - mStyle.origin.y()), 0.0f)); // (the text does not move)
	mGrid->setOrigin(mStyle.origin);
}

void HelpComponent::setOpacity(unsigned char opacity)
{
    GuiComponent::setOpacity(opacity);
    updateGrid();

    // mGrid is null when ShowHelpPrompts is disabled or there are no prompts
    if (mGrid == nullptr)
        return;

    for (auto i = 0; i < mGrid->getChildCount(); i++)
        mGrid->getChild(i)->setOpacity(opacity);
}

void HelpComponent::render(const Transform4x4f& parentTrans)
{
	updateGrid();

	if (mGrid)
	{		
		// Optimize Help rendering by splitting texts & images rendering ( TextComponents use the same shaders programs ) // mGrid->render(trans);
		Transform4x4f trans = parentTrans * getTransform() * mGrid->getTransform();
		
		std::vector<GuiComponent*> textComponents;

		if (Settings::DebugMouse() && mHotItem >= 0)
		{
			auto rect = GetComponentScreenRect(trans, mGrid->getSize());

			Renderer::setMatrix(trans);

			int gx = 0;

			for (int i = 0; i < mGrid->getGridSize().x(); i += 4)
			{
				int width = mGrid->getColWidth(i) + mGrid->getColWidth(i + 1) + mGrid->getColWidth(i + 2);
				int spacing = mGrid->getColWidth(i + 3);

				rect.x = gx - spacing / 2.0f;
				rect.w = width + spacing / 2.0f;

				if (mHotItem == i / 4)
				{
					Renderer::drawRect(rect.x, 0.0f, rect.w, rect.h, 0xFFFFFF10, 0xFFFFFF10);
					break;
				}

				gx += width + spacing;
			}
		}

		for (auto i = 0; i < mGrid->getChildCount(); i++)
		{
			auto child = mGrid->getChild(i);

			if (!child->isKindOf<TextComponent>())
				child->render(trans);
			else
				textComponents.push_back(child);
		}

		for (auto child : textComponents)
			child->render(trans);
	}
}

bool HelpComponent::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{	
	bool ret = false;

	if (mGrid)
	{
		Transform4x4f trans = parentTransform * getTransform() * mGrid->getTransform();

		auto rect = Renderer::getScreenRect(trans, mGrid->getSize(), true);

		if (mStyle.font->getHeight(1.5f) > Renderer::getScreenHeight() - mGrid->getPosition().y())
			rect.h = Renderer::getScreenHeight() - rect.y;

		if (rect.x < 20)
		{
			rect.w += rect.x;
			rect.x = 0;
		}

		if (rect.contains(x, y))
		{
			mIsMouseOver = true;

			ret = true;

			if (pResult != nullptr)
				pResult->push_back(this);
		}
		else 
			mIsMouseOver = false;

		mHotItem = -1;

		for (int i = 0; i < mGrid->getGridSize().x(); i += 4)
		{			
			int width = mGrid->getColWidth(i) + mGrid->getColWidth(i + 1) + mGrid->getColWidth(i + 2) + mGrid->getColWidth(i + 3);

			auto rcItem = Renderer::getScreenRect(trans, Vector2f(width, rect.h), true);
			if (rcItem.contains(x, y))
			{
				mHotItem = i / 4;
				break;
			}

			trans.translate(width, 0);
		}
	}
	else
		mIsMouseOver = false;

	return ret;
}

bool HelpComponent::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button == 1 && pressed && mHotItem >= 0 && mHotItem < mPrompts.size())
	{
		auto action = mPrompts[mHotItem].action;
		if (action != nullptr)
			action();

		return true;
	}

	return button == 1 && mIsMouseOver;
}
