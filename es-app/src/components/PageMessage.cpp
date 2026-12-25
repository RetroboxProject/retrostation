#include "components/PageMessage.h"

#include "ThemeData.h"
#include "UiMetrics.h"

PageMessage::PageMessage(Window* window, const std::string& icon, const std::string& text)
	: GuiComponent(window), mIcon(window), mText(window), mHint(window)
{
	const auto theme = ThemeData::getMenuTheme();
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mIcon.setOrigin(0.5f, 0.0f);
	mIcon.setMaxSize(mSize.x() - 2.0f * UiMetrics::pageMargin(), std::round(UiMetrics::unit() * 0.28f));
	mIcon.setImage(icon);
	mIcon.setColorShift(theme->Text.color);
	addChild(&mIcon);

	mText.setFont(theme->Title.font);
	mText.setColor(theme->Title.color);
	mText.setText(text);
	mHint.setFont(theme->Text.font);
	mHint.setColor(theme->Text.color);

	for (TextComponent* line : { &mText, &mHint })
	{
		line->setHorizontalAlignment(ALIGN_CENTER);
		line->setSize(mSize.x() - 2.0f * UiMetrics::pageMargin(), 0);
		addChild(line);
	}

	setHint("");
}

void PageMessage::setHint(const std::string& hint)
{
	mHint.setText(hint);

	const float gap = std::round(UiMetrics::unit() * 0.03f);
	const float icon = mIcon.getSize().y(); // (a wide picture is not as tall as it can be)
	const float top = std::round((mSize.y() - icon - 2.0f * gap - mText.getSize().y() - mHint.getSize().y()) / 2.0f);
	mIcon.setPosition(mSize.x() / 2.0f, top);
	mText.setPosition(UiMetrics::pageMargin(), top + icon + gap);
	mHint.setPosition(UiMetrics::pageMargin(), mText.getPosition().y() + mText.getSize().y() + gap);
}
