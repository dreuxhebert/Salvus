"""The AI itself: two small networks. The actor flies and sees only the gauges. The critic guesses how well a flight
will end, sees the damage too, and is needed only while training."""
import torch
from torch import nn

import salvus


def layers(inputs, width, outputs, last):
    parts, size = [], inputs
    for _ in range(3):
        linear = nn.Linear(size, width)
        nn.init.orthogonal_(linear.weight, 2 ** 0.5)
        nn.init.zeros_(linear.bias)
        parts += [linear, nn.LayerNorm(width), nn.SiLU()]
        size = width
    end = nn.Linear(size, outputs)
    nn.init.orthogonal_(end.weight, last)
    nn.init.zeros_(end.bias)
    return nn.Sequential(*parts, end)


class Pilot(nn.Module):
    def __init__(self, width=256):
        super().__init__()
        self.width = width
        self.actor = layers(salvus.SEEN, width, salvus.ACTIONS, 0.01)
        self.critic = layers(salvus.SEEN + salvus.TRUTH, 2 * width, 1, 1.0)
        # Starts out trying a bit of everything, with the engines mostly off
        self.spread = nn.Parameter(torch.tensor([-1.0, -1.0, -0.5]))
        with torch.no_grad():
            self.actor[-1].bias[2] = -0.8

    def forward(self, seen):
        return self.actor(seen)

    def choose(self, seen):
        return torch.distributions.Normal(self.actor(seen), self.spread.clamp(-3, 0.5).exp())

    def value(self, seen, truth):
        return self.critic(torch.cat([seen, truth], -1)).squeeze(-1)


def load(path, device="cpu"):
    saved = torch.load(path, map_location=device, weights_only=True)
    if saved["version"] != salvus.VERSION:
        raise SystemExit(f"{path} was trained with another version of the simulation ({saved['version']}, now {salvus.VERSION}). Start a new run.")
    pilot = Pilot(saved["width"]).to(device)
    pilot.load_state_dict(saved["pilot"])
    return pilot, saved
