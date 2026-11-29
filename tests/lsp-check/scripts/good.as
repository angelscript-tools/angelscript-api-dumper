// Uses only names that tests/host.cpp registers.
void onEvent(int code)
{
    Host::log("event " + code);
}

int main()
{
    Vec2 position(1.0f, 2.0f);
    float distance = position.length() + position.x + position.y;

    EntityId id = 7;
    Color tint = Color::Green;
    Callback@ handler = onEvent;
    handler(int(id));

    array<int> counts = {1, 2, 3};
    string label = "limit " + MaxEntities + " " + counts.length();
    Host::log(label);

    return int(distance) + int(tint);
}
