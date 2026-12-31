#include <chrono>
#include "views/MainTabs.h"
#include "resources/TextureResource.h"
#include "views/Palette.h"
#include "views/ViewController.h"

#include "renderers/Renderer.h"
#include "ThemeData.h"
#include "UiMetrics.h"
#include "LocaleES.h"
#include "Window.h"
#include "components/ImageComponent.h"
#include "Paths.h"
#include "utils/FileSystemUtil.h"
#include <map>
#include <memory>

#include <algorithm>
#include <cmath>
#include <vector>

static float luma(unsigned int rgba, unsigned int under)
{
	float a = (rgba & 0xFF) / 255.0f;
	auto channel = [&](int shift) { return (((rgba >> shift) & 0xFF) * a + ((under >> shift) & 0xFF) * (1.0f - a)) / 255.0f; };
	return 0.299f * channel(24) + 0.587f * channel(16) + 0.114f * channel(8);
}

unsigned int menuSelectionColor()
{
	unsigned int color = ThemeData::getMenuTheme()->Text.selectorColor;
	return (color & 0xFF) >= 0x80 ? color : 0xFFFFFF30;
}

unsigned int cursorColor()
{
	const auto& theme = ThemeData::getMenuTheme();
	const unsigned int selector = theme->Text.selectorColor;
	return ((selector & 0xFF) >= 0x80 ? selector : theme->Text.color) | 0xFF; // (a theme may have it see-through: then the text)
}

unsigned int menuSelectionTextColor()
{
	auto theme = ThemeData::getMenuTheme();
	unsigned int background = menuSelectionColor();
	unsigned int text = (background & 0xFF) >= 0x80 ? theme->Text.selectedColor : theme->Text.color;

	// over the dark base the views are drawn on
	if (fabsf(luma(background, Palette::NIGHT) - luma(text, Palette::NIGHT)) >= 0.35f)
		return text;

	return luma(background, Palette::NIGHT) > 0.5f ? 0x000000FF : 0xFFFFFFFF;
}

unsigned int menuPanelColor()
{
	return ThemeData::getMenuTheme()->getPanelColor();
}

unsigned int faintText(unsigned int alpha)
{
	return withAlpha(ThemeData::getMenuTheme()->Text.color, alpha);
}

// Light when the background of the menus is lighter than the text drawn on it. Going by the text alone was wrong for a theme
// with a dark panel and grey text: the wallpaper was dark and the fades at its edges were light.
bool lightScheme()
{
	return ThemeData::getMenuTheme()->isLight();
}

bool lightScreen()
{
	return ViewController::hasInstance() ? ViewController::get()->lightScreen() : lightScheme();
}

unsigned int statusTextColor(bool light)
{
	return Palette::STATUS.of(light);
}

// a part of the height, but never sharper than what a panel of that height can have
float panelRadius(float height)
{
	return std::max(4.0f, std::min(height * 0.3f, Renderer::getScreenHeight() * 0.022f));
}

// The contour of a rounded shape that is `grow` bigger at each side and `drop` lower, in the color it has there
struct Contour
{
	float grow, drop;
	unsigned int color;
};

// What is between each contour of a shape and the next one, each fading into the other: all of it in one draw. With `filled`, what is
// inside of the first one too
static void drawContours(float x, float y, float w, float h, float radius, const std::vector<Contour>& contours, bool filled = false)
{
	// around the four corners (the same centers for all), from the top left; the larger the corner, the more steps
	const int steps = radius < 1.0f ? 1 : std::min(24, std::max(6, (int)std::ceil(radius * 0.35f)));
	const float cx[4] = { x + radius, x + w - radius, x + w - radius, x + radius };
	const float cy[4] = { y + radius, y + radius, y + h - radius, y + h - radius };

	std::vector<Vector2f> around;
	for (int corner = 0; corner < 4; corner++)
		for (int i = 0; i <= steps; i++)
		{
			const float angle = (float)M_PI * (1.0f + 0.5f * (corner + (float)i / (float)steps));
			around.push_back(Vector2f(std::cos(angle), std::sin(angle)));
		}

	const int count = (int)around.size();
	const auto vertex = [&](const Contour& contour, int i)
	{
		const int corner = i % count / (steps + 1);
		const float distance = std::max(0.0f, radius + contour.grow);
		return Renderer::Vertex(Vector2f(cx[corner] + around[i % count].x() * distance, cy[corner] + around[i % count].y() * distance + contour.drop),
			Vector2f(0, 0), Renderer::convertColor(contour.color));
	};

	std::vector<Renderer::Vertex> strip;
	strip.reserve((contours.size() - 1) * (2 * count + 4) + count);

	// (from one side to the other and back, around it)
	for (int i = 0; filled && i < count; i++)
		strip.push_back(vertex(contours[0], i % 2 == 0 ? i / 2 : count - (i + 1) / 2));

	for (size_t band = 0; band + 1 < contours.size(); band++)
	{
		// (a point twice at each side of the joint: nothing is drawn between two bands)
		if (!strip.empty())
		{
			strip.push_back(strip.back());
			strip.push_back(vertex(contours[band], 0));
		}

		for (int i = 0; i <= count; i++) // closed: the last one is the first
		{
			strip.push_back(vertex(contours[band], i));
			strip.push_back(vertex(contours[band + 1], i));
		}
	}

	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());
}

void drawPanel(float x, float y, float w, float h, unsigned int color, float radius)
{
	if (radius < 0)
		radius = panelRadius(h);

	radius = std::min(radius, std::min(w, h) / 2);
	if (radius < 1.0f)
		Renderer::drawRect(x, y, w, h, color);
	else // (the edge takes a pixel to fade, so the curves have no steps)
		drawContours(x, y, w, h, radius, { { -0.5f, 0.0f, color }, { 0.5f, 0.0f, color & 0xFFFFFF00 } }, true);
}

void drawCard(float x, float y, float w, float h, unsigned int color, float radius)
{
	radius = std::min(radius < 0 ? uiRadius() : radius, std::min(w, h) / 2);
	drawShadow(x, y, w, h, radius);
	drawPanel(x, y, w, h, color, radius);

	// the hairline, inside: the color of the text, very faint, so it is seen on light and on dark
	const float line = std::max(1.0f, std::round(UiMetrics::unit() / 720.0f));
	const unsigned int edge = faintText(0x2A), none = edge & 0xFFFFFF00;
	drawContours(x, y, w, h, radius, { { -line - 0.5f, 0.0f, none }, { -line + 0.5f, 0.0f, edge }, { -0.5f, 0.0f, edge }, { 0.5f, 0.0f, none } });
}

void drawTag(float x, float y, float w, float h, unsigned int color, float radius)
{
	drawPanel(x - radius, y - radius, radius + w, radius + h, color, radius);
}

void drawRaised(Window* window, const Transform4x4f& trans, float x, float y, float w, float h, unsigned int color, float radius)
{
	Renderer::setMatrix(trans);
	drawShadow(x, y, w, h, radius);
	drawPanel(x, y, w, h, color, radius);
	drawVolume(window, trans, x, y, w, h, radius);
}

unsigned int pagePanelColor(float strength)
{
	const auto& theme = ThemeData::getMenuTheme();
	return theme->getSteppedPageColor((theme->isLight() ? -0.07f : 0.06f) * strength); // (a card is lighter than what it is on)
}

unsigned int lighter(unsigned int rgba, float amount)
{
	unsigned int out = rgba & 0xFF;
	for (int shift = 24; shift >= 8; shift -= 8)
	{
		const float channel = (float)((rgba >> shift) & 0xFF);
		out |= (unsigned int)(channel + (255.0f - channel) * amount) << shift;
	}

	return out;
}

float buttonLight(float light, bool pressed, bool hover, int deltaTime)
{
	const float target = pressed ? 0.8f : hover ? 0.4f : 0.0f;
	return light + (target - light) * std::min(1.0f, deltaTime / (target > light ? 60.0f : 220.0f));
}

unsigned int buttonFill(float light)
{
	return faintText((unsigned int)(0x30 + 0x48 * light));
}

void drawButton(Window* window, const Transform4x4f& trans, const Renderer::Rect& rect, unsigned int fill, bool selected, bool round)
{
	const float x = (float)rect.x, y = (float)rect.y, w = (float)rect.w, h = (float)rect.h;
	const float radius = round ? std::min(w, h) / 2.0f : uiRadius();

	drawRaised(window, trans, x, y, w, h, fill, radius);
	if (selected)
		drawOutline(x, y, w, h, cursorColor(), uiLine(), radius);
}

float viewTop()
{
	return UiMetrics::pageTop() + 3 * uiLine();
}

float uiLine()
{
	return std::max(4.0f, Renderer::getScreenHeight() * 0.0065f);
}

float uiRadius()
{
	return UiMetrics::radius();
}

float cursorPulse()
{
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	return 1.0f - 0.38f * (0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1));
}

// The thin rings at each side of the main one of an outline
static float outlineHalo(float line)
{
	return std::max(1.5f, line * 0.4f);
}

float outlineReach()
{
	return uiLine() + 2.0f * outlineHalo(uiLine()) + 0.5f;
}

// The ring of the cursor, around the shape without covering it, in two tones: the color given, between two thin
// rings of the opposite one, so it is seen over anything, light or dark (a picture, a panel, the page). It breathes between the color and a
// dimmer shade of it.
void drawOutline(float x, float y, float w, float h, unsigned int color, float line, float radius)
{
	if (line < 0)
		line = uiLine();
	if (radius < 0)
		radius = uiRadius();

	radius = std::min(radius, std::min(w, h) / 2);

	const float keep = cursorPulse();
	const unsigned int shaded = (((unsigned int)((color >> 24 & 0xFF) * keep)) << 24) | (((unsigned int)((color >> 16 & 0xFF) * keep)) << 16) |
		(((unsigned int)((color >> 8 & 0xFF) * keep)) << 8) | (color & 0xFF);

	// the opposite of the color: dark for a light one, light for a dark one
	const float luminance = (0.299f * (color >> 24 & 0xFF) + 0.587f * (color >> 16 & 0xFF) + 0.114f * (color >> 8 & 0xFF)) / 255.0f;
	const unsigned int contrast = (luminance < 0.5f ? 0xFFFFFF00 : 0x00000000) | (color & 0xFF);
	const float halo = outlineHalo(line);

	// the main ring is `line` thick, with a thin one on each side; all of it is outside of the shape, which is
	// not covered. Each edge takes a pixel to fade into what is next to it, so the curves have no steps
	const float inner = halo, main = halo + line, outer = halo + line + halo;
	const unsigned int none = contrast & 0xFFFFFF00;
	drawContours(x, y, w, h, radius, {
		{ outer + 0.5f, 0.0f, none }, { outer - 0.5f, 0.0f, contrast },
		{ main + 0.5f, 0.0f, contrast }, { main - 0.5f, 0.0f, shaded },
		{ inner + 0.5f, 0.0f, shaded }, { inner - 0.5f, 0.0f, contrast },
		{ 0.5f, 0.0f, contrast }, { -0.5f, 0.0f, none } });
}

// Only outside of the shape, so a panel that is see-through is not darker for it
void drawShadow(float x, float y, float w, float h, float radius, float reach, float strength)
{
	if (reach < 0)
		reach = std::min(h * 0.3f, uiRadius());

	// always dark; fainter under a light theme, where a shadow is only a hint, and around a disc, where it is seen all at once
	if (lightScheme())
		strength *= 0.6f;
	if (radius >= std::min(w, h) / 2)
		strength *= 0.6f;

	// (two bands: it loses most of its strength close to the shape)
	const auto at = [&](float distance, float fall) { return Contour { reach * distance, reach * distance * 0.5f, (unsigned int)(255.0f * std::min(1.0f, strength) * fall) }; };
	drawContours(x, y, w, h, std::min(radius, std::min(w, h) / 2), { at(1.0f, 0.0f), at(0.45f, 0.35f), at(0.0f, 1.0f) });
}

float sectionFadeOpacity(float elapsed)
{
	if (elapsed < SECTION_FADE_OUT)
		return elapsed / SECTION_FADE_OUT;

	if (elapsed < SECTION_FADE_OUT + SECTION_FADE_WAIT)
		return 1.0f;

	float back = (elapsed - SECTION_FADE_OUT - SECTION_FADE_WAIT) / SECTION_FADE_IN;
	return std::max(0.0f, 1.0f - back);
}

std::string sectionTransitionStyle()
{
	if (Settings::animationsOff())
		return "instant";

	const std::string style = Settings::TransitionStyle();
	if (style == "instant" || style == "fade")
		return style;

	return "slide";
}

void drawEdgeFades(float width, float height, bool light)
{
	const unsigned int rgb = withAlpha(Palette::BACKGROUND.of(light), 0);

	// the same at both edges: a soft ramp (it eases out) that never gets to opaque
	const float fade = height * 0.20f;
	const float strongest = 0.7f;
	const int steps = 8;

	// both ramps in one draw: a strip of rows (the colors go from one row to the next)
	std::vector<Renderer::Vertex> top, bottom;
	top.reserve(2 * (steps + 1));
	bottom.reserve(2 * (steps + 1));

	auto row = [&](std::vector<Renderer::Vertex>& rows, float y, float t)
	{
		const unsigned int c = Renderer::convertColor(rgb | (unsigned int)(strongest * (1.0f - t) * (1.0f - t) * 255.0f));
		rows.push_back(Renderer::Vertex(Vector2f(0.0f, y), Vector2f(0, 0), c));
		rows.push_back(Renderer::Vertex(Vector2f(width, y), Vector2f(0, 0), c));
	};

	// the top, from the edge in; the bottom, from the inside out to the edge
	for (int i = 0; i <= steps; i++)
		row(top, (float)i / steps * fade, (float)i / steps);

	for (int i = steps; i >= 0; i--)
		row(bottom, height - (float)i / steps * fade, (float)i / steps);

	// joined by repeating the last vertex of the first and the first of the second
	std::vector<Renderer::Vertex> strip = top;
	strip.push_back(top.back());
	strip.push_back(bottom.front());
	strip.insert(strip.end(), bottom.begin(), bottom.end());

	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());
}

// (one window, so one set of pictures) A picture of light and shade for a shape of this size: a faint light from the top, a little shade at the bottom and a thin
// rim that is light above and dark below. It goes over the fill of the shape, under what is drawn on it.
static std::map<std::string, std::unique_ptr<ImageComponent>>& volumes = *new std::map<std::string, std::unique_ptr<ImageComponent>>(); // (never deleted: the window goes before)

static ImageComponent* volumeFor(Window* window, float w, float h, float radius)
{
	// Sizes are rounded up to a multiple of 4 so that many shapes share one picture; the picture is then resized to the real size
	const auto quantize = [](float v) { return std::max(4, ((int)std::ceil(v) + 3) / 4 * 4); };
	const int pw = quantize(w), ph = quantize(h);
	const int pr = std::max(0, (int)std::round(std::min(radius * pw / std::max(w, 1.0f), std::min(pw, ph) / 2.0f)));
	const std::string key = std::to_string(pw) + "x" + std::to_string(ph) + "_" + std::to_string(pr) + (lightScheme() ? "l" : "d");

	auto found = volumes.find(key);
	if (found != volumes.end())
	{
		found->second->setResize(w, h);
		return found->second.get();
	}

	// Only a few shapes are in use at any time; when the sizes change a lot (editing the tiles, say) start again
	// instead of keeping every picture. The caller uses the picture straight away, so none is in use here.
	if (volumes.size() >= 24)
		volumes.clear();

	// Lit from above: a faint light that goes down to the middle, and a little shade in the last part
	const std::string top = lightScheme() ? "0.1" : "0.065";
	const std::string size = std::to_string(pw) + "\" height=\"" + std::to_string(ph);
	const std::string rect = "x=\"0.75\" y=\"0.75\" width=\"" + std::to_string(pw - 1.5f) + "\" height=\"" + std::to_string(ph - 1.5f) + "\" rx=\"" + std::to_string(std::max(0.0f, pr - 0.75f)) + "\"";

	const std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + size + "\" viewBox=\"0 0 " + std::to_string(pw) + " " + std::to_string(ph) + "\">"
		"<defs><linearGradient id=\"v\" gradientUnits=\"userSpaceOnUse\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" + std::to_string(ph) + "\">"
		"<stop offset=\"0\" stop-color=\"#ffffff\" stop-opacity=\"" + top + "\"/><stop offset=\"0.5\" stop-color=\"#ffffff\" stop-opacity=\"0\"/>"
		"<stop offset=\"0.6\" stop-color=\"#000000\" stop-opacity=\"0\"/><stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0.07\"/></linearGradient>"
		"<linearGradient id=\"r\" gradientUnits=\"userSpaceOnUse\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"" + std::to_string(ph) + "\">"
		"<stop offset=\"0\" stop-color=\"#ffffff\" stop-opacity=\"0.2\"/><stop offset=\"0.5\" stop-color=\"#ffffff\" stop-opacity=\"0.0\"/>"
		"<stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0.14\"/></linearGradient></defs>"
		"<rect " + rect + " fill=\"url(#v)\"/><rect " + rect + " fill=\"none\" stroke=\"url(#r)\" stroke-width=\"1.5\"/></svg>";

	auto texture = TextureResource::get("", false, true);
	texture->initSVGFromMemory(svg.data(), svg.size());

	auto image = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	image->setImage(texture);
	image->setResize(w, h);
	image->setOrigin(0.0f, 0.0f);
	return (volumes[key] = std::move(image)).get();
}

void drawVolume(Window* window, const Transform4x4f& trans, float x, float y, float w, float h, float radius)
{
	ImageComponent* volume = volumeFor(window, w, h, std::min(radius, std::min(w, h) / 2));
	volume->setPosition(x, y);
	volume->render(trans);
	Renderer::setMatrix(trans);
}
