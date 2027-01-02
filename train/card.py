"""Can PyTorch calculate on this graphics card? setup.bat asks this before the speed test.   python card.py"""
import sys
import warnings

import torch

MISSING = """PyTorch finds no NVIDIA graphics card it can use. If this PC has one, its driver is probably too old.
Get the newest driver from https://www.nvidia.com/drivers, restart the PC and run setup.bat again.
Without a graphics card, train.bat still works, only much slower."""
UNFIT = """This PyTorch ({version}) can't calculate on your {name}.
Run setup.bat again: it replaces PyTorch with the version that fits Salvus.
If you see this again after that, the card needs another PyTorch. Nothing is wrong with your PC.
What PyTorch said: {error}"""


def problem():
    """What is wrong in plain words, or None. It really calculates: a card can be found and still not fit."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")          # PyTorch warns with a page of text, the words above say the same
        if not torch.cuda.is_available():
            return MISSING
        name = "graphics card"
        try:
            name = torch.cuda.get_device_name()
            x = torch.ones(8, 8, device="cuda")
            torch.nn.functional.layer_norm(x @ x, (8,)).sum().item()
        except (RuntimeError, AssertionError) as e:
            return UNFIT.format(version=torch.__version__, name=name, error=str(e).strip().splitlines()[0])


if __name__ == "__main__":
    wrong = problem()
    if wrong:
        sys.exit("\n" + wrong)
    print(f"ok       {torch.cuda.get_device_name()} works with PyTorch {torch.__version__}")
