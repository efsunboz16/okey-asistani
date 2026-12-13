"""Python'dan sürülen oyun döngüsü.

Hız gereken yerlerde (arena) oyunlar tamamen C++'ta oynanır (`okey_engine.play_games`).
Bu döngü, Python'da yazılmış botları (ve ileride insan/uygulama girdisini) aynı oyun
motoruyla oynatmak içindir. Bir bot, `act(obs, rng) -> okey_engine.Action` arayüzüne
sahip herhangi bir nesnedir; C++ botları (`okey_engine.make_bot`) da bu arayüze uyar.
"""

from __future__ import annotations

from typing import Protocol

import okey_engine as oe


class Bot(Protocol):
    def act(self, obs: oe.Observation, rng: oe.Rng) -> oe.Action: ...


def play_python(
    bots: list[Bot],
    deal_seed: int,
    starting_seat: int = 0,
    bot_seed: int = 0,
    rules: oe.RulesProfile | None = None,
    max_turns: int = 1000,
    include_events: bool = False,
) -> oe.GameResult:
    """Bir oyunu Python döngüsüyle oynatır. Aynı tohumlarla `oe.play_game` ile aynı sonucu verir.

    Olay günlüğü, `include_events` açıksa ya da botun `needs_events` özelliği doğruysa verilir.
    """
    if len(bots) != 4:
        raise ValueError("4 bot gerekli")
    game = oe.Game(rules, deal_seed, starting_seat, max_turns)
    rngs = oe.seat_rngs(bot_seed)
    while not game.finished:
        seat = game.turn_seat
        wants_events = include_events or getattr(bots[seat], "needs_events", False)
        action = bots[seat].act(game.observe(seat, wants_events), rngs[seat])
        game.apply(seat, action)
    return game.result
