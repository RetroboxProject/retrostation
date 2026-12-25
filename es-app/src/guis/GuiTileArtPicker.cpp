#include "guis/GuiTileArtPicker.h"

#include <algorithm>

#include "LocaleES.h"
#include "ThemeData.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"

namespace
{
	const float GAP = 12.0f;
}

GuiTileArtPicker::GuiTileArtPicker(Window* window, const std::string& title, const std::string& subtitle, const std::vector<Entry>& entries, int current, const DoneFunc& onDone)
	: GuiGridPicker(window, title, subtitle), mEntries(entries), mOnDone(onDone)
{
	layoutGrid(GAP);

	// the cursor starts on the picture the tile has
	goTo(current);
	showPage();
}

void GuiTileArtPicker::buildCells(int count)
{
	mImages.clear();
	mLabels.clear();

	auto theme = ThemeData::getMenuTheme();

	for (int i = 0; i < count; i++)
	{
		const Entry& entry = mEntries[mPage * perPage() + i];
		const Vector4f& rect = cellRect(i);

		auto image = std::make_shared<ImageComponent>(mWindow);
		image->setOrigin(0.5f, 0.5f);
		image->setIsLinear(true);
		image->setAllowFading(false);

		const float labelH = theme->TextSmall.font->getHeight() * 1.3f;
		image->setPosition(rect.x() + rect.z() / 2, rect.y() + (rect.w() - labelH) / 2);
		image->setMaxSize(rect.z() - 16, rect.w() - labelH - 12);
		if (!entry.preview.empty())
			image->setImage(entry.preview);
		mImages.push_back(image);

		auto label = std::make_shared<TextComponent>(mWindow);
		label->setFont(theme->TextSmall.font);
		label->setColor(theme->Text.color);
		label->setHorizontalAlignment(ALIGN_CENTER);
		label->setVerticalAlignment(ALIGN_CENTER);
		label->setPosition(rect.x(), rect.y() + rect.w() - labelH - 2);
		label->setSize(rect.z(), labelH);
		label->setText(entry.label);
		mLabels.push_back(label);
	}
}

void GuiTileArtPicker::cursorChanged()
{
	mDetails.setText(_("PAGE") + " " + std::to_string(mPage + 1) + "/" + std::to_string(pageCount()));
}

void GuiTileArtPicker::finish(Result result)
{
	if (finished())
		return;

	markFinished();
	mResult = result;
}

void GuiTileArtPicker::report()
{
	auto onDone = mOnDone;
	const Result result = mResult;
	const int index = mEntries.empty() ? -1 : selectedItem();

	delete this;

	if (onDone != nullptr)
		onDone(result, index);
}

void GuiTileArtPicker::renderCell(const Transform4x4f& trans, int cell, const Vector4f& rect)
{
	if (mEntries[mPage * perPage() + cell].more)
	{
		// one of the last options: a plus sign where a picture would be
		auto theme = ThemeData::getMenuTheme();

		Renderer::setMatrix(trans);
		const float side = std::min(rect.z(), rect.w()) * 0.3f;
		const float cx = rect.x() + rect.z() / 2, cy = rect.y() + rect.w() * 0.4f, t = side * 0.14f;
		Renderer::drawRect(cx - side / 2, cy - t / 2, side, t, theme->Text.color);
		Renderer::drawRect(cx - t / 2, cy - side / 2, t, side, theme->Text.color);
	}
	else
		mImages[cell]->render(trans);

	mLabels[cell]->render(trans);
}

std::vector<HelpPrompt> GuiTileArtPicker::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("l", _("PREVIOUS PAGE")));
	prompts.push_back(HelpPrompt("r", _("NEXT PAGE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
	return prompts;
}
