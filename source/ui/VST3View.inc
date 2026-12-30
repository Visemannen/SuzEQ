// Included inside JUCE's Windows VST3 ContentWrapperComponent (see cmake/).
// Keep confirmed logical dimensions separate from physical HWND rounding.
struct Request
{
    SuzEQ::EditorView view;
    float host;
    Point<int> pixels;
};

SuzEQ::ViewClient* client = nullptr;
Request confirmed {};
std::optional<Request> pending;

void initialiseView()
{
    client = dynamic_cast<SuzEQ::ViewClient*> (pluginEditor.get());
    jassert (client != nullptr);
    auto view = client->currentView();
    const auto host = owner.scaleFactor.get();
    confirmed = { view, host, view.pixels (host) };
}

Rectangle<int> getSizeToContainChild() const
{
    return { confirmed.pixels.x, confirmed.pixels.y };
}

bool isRequestedSize (const ViewRect& proposed) const
{
    if (!pending) return false;
    const auto r = convertFromHostBounds (proposed).toNearestInt();
    return r.getWidth() == pending->pixels.x && r.getHeight() == pending->pixels.y;
}

void commitView (Request next)
{
    const ScopedValueSetter<bool> guard (resizingChild, true);
    confirmed = next;
    owner.lastReportedSize.reset();
    lastBounds = getSizeToContainChild();
    setSize (next.pixels.x, next.pixels.y);
    client->applyView (next.view, next.host);
    repaint();
}

// onSize is the acknowledgement, including when it arrives after resizeView.
void acceptSize (int w, int h)
{
    if (client == nullptr || w <= 0 || h <= 0) return;
    const Point<int> actual { w, h };
    auto request = std::exchange (pending, std::nullopt);
    if (request && actual == request->pixels)
    {
        commitView (*request);
        return;
    }
    if (actual == confirmed.pixels) return;

    // A free host resize can land between design units. Never feed an
    // outward-rounded rectangle back into the next DPI change.
    auto view = confirmed.view;
    auto factor = view.scale (confirmed.host);
    if (w + 1 < factor * view.minW || h + 1 < factor * view.minH)
    {
        view = view.fitted (actual, confirmed.host);
        factor = view.scale (confirmed.host);
    }
    view.width = jlimit (view.minW, view.maxW, roundToInt (w / factor));
    view.height = jlimit (view.minH, view.maxH, roundToInt (h / factor));
    commitView ({ view, confirmed.host, actual });
}

bool request (SuzEQ::EditorView view, float host)
{
    const Request next { view, host, view.pixels (host) };
    if (owner.plugFrame == nullptr)
    {
        commitView (next);
        return true;
    }

    pending = next;
    auto bounds = convertToHostBounds (Rectangle<float> ((float) next.pixels.x, (float) next.pixels.y));
    const auto result = owner.plugFrame->resizeView (&owner, &bounds);
    if (result != kResultTrue && pending)
    {
        pending.reset();
        return false;
    }
    return true;
}

bool requestView (SuzEQ::EditorView view) override
{
    return request (view, confirmed.host);
}

void childBoundsChanged (Component*) override
{
    if (resizingChild || client == nullptr) return;
    const auto view = client->currentView();
    if (view == confirmed.view) return;
    // JUCE's resize handle has already changed the child. Roll back while
    // waiting for an asynchronous response or when the host declines.
    requestView (view);
    if (client->currentView() != confirmed.view)
        commitView (confirmed);
}

void resizeHostWindow()
{
    if (client != nullptr && owner.plugFrame != nullptr)
        requestView (confirmed.view);
}

void setEditorScaleFactor (float scale)
{
    if (client != nullptr && scale > 0 && scale <= 16)
        request (confirmed.view, scale);
}
