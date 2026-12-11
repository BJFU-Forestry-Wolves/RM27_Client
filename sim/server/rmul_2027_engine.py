"""Deterministic RMUL 2027 referee simulation, independent of transports."""

from dataclasses import asdict, dataclass, field
from math import isfinite

RULESETS = ("rmuc_2026", "rmul_2027_3v3", "rmul_2027_1v1")
ZONES = ("RedHighland", "Center", "BlueHighland")
TEAMS = ("red", "blue")
INCOME = {299: 200, 239: 200, 179: 200, 119: 300, 59: 300}


def team_of(robot_id):
    return "blue" if robot_id >= 100 else "red"


@dataclass
class Zone:
    active: dict = field(default_factory=lambda: dict.fromkeys(TEAMS, False))
    progress: dict = field(default_factory=lambda: dict.fromkeys(TEAMS, 0))
    owner: str | None = None

    def advance(self, active):
        red, blue = (active[team] for team in TEAMS)
        if red != blue:
            own, other = TEAMS if red else TEAMS[::-1]
            if self.progress[other] > 0:
                self.progress[other] -= 1
                if self.progress[other] == 0:
                    self.owner = None
            else:
                self.progress[own] = min(5, self.progress[own] + 1)
                if self.progress[own] == 5:
                    self.owner = own
        elif not red and self.owner:
            for team in TEAMS:
                self.progress[team] = max(0, self.progress[team] - 1)
            if self.progress[self.owner] == 0:
                self.owner = None


@dataclass
class Robot:
    max_hp: int
    power: int
    max_heat: int
    cooling: int
    ammo: int
    speed: float | None = None
    hp: float = field(init=False)
    heat: float = 0
    chassis: int = 1
    shooter: int = 1
    assembled: bool = False
    upgraded: bool = False
    heat_locked: bool = False
    heat_permanent: bool = False
    yellow_until: float = 0
    red_card: bool = False
    yellow_cards: int = 0
    online: bool = True
    supply: bool = False
    deaths: int = 0
    respawn: float = 0
    invincible_until: float = 0
    weakened: bool = False
    highland_at: float | None = None
    last_card: str | None = None
    last_card_at: float = 0
    tunnel_at: float | None = None
    shots: int = 0
    first_shot: float | None = None
    first_hit: float | None = None
    damage: float = 0
    small_injury: float = 0
    large_injury: float = 0
    other_injury: float = 0
    killer: int = 0

    def __post_init__(self):
        self.hp = self.max_hp

    def defense(self, now):
        return 25 if self.highland_at is not None and now < self.highland_at + 2 else 0

    def cooling_multiplier(self, now):
        return 1.5 if self.tunnel_at is not None and self.tunnel_at <= now < self.tunnel_at + 60 else 1


class Rmul2027Engine:
    STEP = 0.1

    def __init__(self, ruleset):
        if ruleset not in RULESETS[1:]:
            raise ValueError("Expected an RMUL 2027 ruleset")
        self.ruleset = ruleset
        self.duel = ruleset == RULESETS[2]
        self.duration = 120 if self.duel else 300
        self.round = 0
        self.reset()

    def reset(self):
        self.round += 1
        self.stage = 1
        self.stage_remaining = 120 if self.duel else 180
        self.paused = False
        self.steps = 0
        self._carry = 0.0
        self.result = None
        self.reason = None
        self.robots = {}
        for side in (0, 100):
            self.robots[3 + side] = (Robot(200, 120, 80, 12, 200, 25)
                                     if self.duel else Robot(350, 75, 88, 24, 0))
            if not self.duel:
                self.robots[1 + side] = Robot(100, 50, 0, 0, 0)
                self.robots[7 + side] = Robot(400, 100, 260, 30, 750)
        self.zones = {} if self.duel else {name: Zone() for name in ZONES}
        self.control = dict.fromkeys(TEAMS, 600)
        self.balance = dict.fromkeys(TEAMS, 0)
        self.total_gold = dict.fromkeys(TEAMS, 0)
        self.grants = {team: set() for team in TEAMS}
        self.zone_robots = {name: dict.fromkeys(TEAMS, ()) for name in self.zones}
        self.events = []

    @property
    def now(self):
        return self.steps / 10

    @property
    def remaining(self):
        return max(0.0, self.duration - self.now)

    @property
    def playing(self):
        return self.stage == 4 and not self.paused

    def start(self, countdown=False):
        if self.stage == 1:
            self.stage = 3 if countdown else 4
            self.stage_remaining = 5 if countdown else 0

    def pause(self):
        self.paused = True

    def resume(self):
        self.paused = False

    def tick(self, dt):
        if not isfinite(dt) or dt < 0:
            raise ValueError("dt must be finite and non-negative")
        if self.paused or self.stage == 5:
            return
        self._carry += dt
        while self._carry >= self.STEP - 1e-9 and self.stage != 5:
            self._carry = max(0, self._carry - self.STEP)
            if self.stage < 4:
                self.stage_remaining = max(0, round(self.stage_remaining - self.STEP, 6))
                if not self.stage_remaining:
                    self.stage += 1
                    self.stage_remaining = {2: 15, 3: 5, 4: 0}[self.stage]
                continue
            self.steps += 1
            self._step_robots()
            if not self.duel and self.steps % 10 == 0:
                self._step_control()
                income = INCOME.get(int(self.remaining), 0)
                for team in TEAMS:
                    self._grant(team, income)
            if not self.remaining and self.stage != 5:
                if self.duel:
                    self._settle_duel()
                else:
                    self._settle_control()

    def _grant(self, team, coins):
        self.balance[team] += coins
        self.total_gold[team] += coins

    def _deficit(self, team):
        other = TEAMS[1 - TEAMS.index(team)]
        return self.control[other] - self.control[team]

    def _comeback(self):
        for team in TEAMS:
            for threshold in (200, 400):
                if self._deficit(team) >= threshold and threshold not in self.grants[team]:
                    self.grants[team].add(threshold)
                    self._grant(team, 200)

    def set_zone(self, zone, team, active, robot_ids=None):
        if zone not in self.zones or team not in TEAMS:
            raise ValueError("Invalid control zone or team")
        if robot_ids is None:
            robot_ids = [robot_id for robot_id in self.robots if team_of(robot_id) == team]
        if any(robot_id not in self.robots or team_of(robot_id) != team for robot_id in robot_ids):
            raise ValueError("Robot does not belong to the specified team")
        self.zones[zone].active[team] = bool(active)
        self.zone_robots[zone][team] = tuple(robot_ids)

    def _step_control(self):
        for name, zone in self.zones.items():
            active = {team: zone.active[team] and any(
                (robot := self.robots[robot_id]).hp > 0 and robot.online
                and not robot.weakened and not robot.red_card
                for robot_id in self.zone_robots[name][team]) for team in TEAMS}
            zone.advance(active)
            if zone.owner:
                enemy = TEAMS[1 - TEAMS.index(zone.owner)]
                self.control[enemy] = max(0, self.control[enemy] - 1)
        self._comeback()
        if not all(self.control.values()):
            self._settle_control()

    def _step_robots(self):
        for robot_id, robot in self.robots.items():
            robot.heat = max(0, robot.heat - robot.cooling * robot.cooling_multiplier(self.now) * self.STEP)
            if robot.heat < 1e-8:
                robot.heat = 0
                robot.heat_locked = robot.heat_permanent
            if self.duel or not robot.online or robot.red_card:
                continue
            deficit = self._deficit(team_of(robot_id))
            reduction = 0.50 if deficit >= 400 else 0.33 if deficit >= 200 else 0
            if robot.hp == 0:
                robot.respawn = min(robot.deaths * 5, robot.respawn + self.STEP / (1 - reduction))
                if robot.respawn >= robot.deaths * 5 - 1e-8:
                    robot.hp = robot.max_hp / 5
                    robot.small_injury = robot.large_injury = robot.other_injury = 0
                    robot.killer = 0
                    robot.invincible_until = self.now + 30
                    robot.weakened = True
                    if robot.supply:
                        self.set_supply(robot_id, True)
            elif robot.supply:
                robot.hp = min(robot.max_hp, robot.hp + robot.max_hp * (reduction or 0.25) * self.STEP)

    def set_supply(self, robot_id, active):
        if self.duel:
            raise ValueError("Supply zones are disabled in 1V1")
        robot = self.robots[robot_id]
        robot.supply = bool(active)
        if active and robot.hp > 0:
            robot.weakened = False
            robot.invincible_until = 0

    def exchange(self, robot_id, command, rounds):
        robot = self.robots[robot_id]
        expected, batch = {1: (3, 10), 2: (1, 1)}.get(command, (0, 1))
        team = team_of(robot_id)
        cost = rounds // batch * 10
        if (self.duel or not self.playing or robot_id % 100 != expected or not robot.supply
                or robot.hp <= 0 or not robot.online or robot.red_card
                or rounds <= 0 or rounds % batch or cost > self.balance[team]):
            return False
        self.balance[team] -= cost
        robot.ammo += rounds
        return True

    def select_performance(self, robot_id, shooter=None, chassis=None):
        if (self.duel or self.stage != 1 or self.paused or robot_id % 100 != 3
                or shooter not in (None, 1, 2) or chassis not in (None, 1, 2)
                or (shooter is None and chassis is None)):
            return False
        robot = self.robots[robot_id]
        if shooter is not None:
            robot.shooter = shooter
            robot.max_heat, robot.cooling = ((88, 24), (230, 14))[shooter - 1]
        if chassis is not None:
            robot.chassis = chassis
            robot.max_hp, robot.power = ((350, 75), (300, 90))[chassis - 1]
            robot.hp = robot.max_hp
        return True

    def assemble(self, robot_id):
        robot = self.robots[robot_id]
        if self.duel or robot_id % 100 != 1 or robot.hp <= 0 or robot.assembled:
            return False
        robot.assembled = True
        self.event(16)
        return True

    def card(self, robot_id, card):
        if self.duel or card not in ("Highland", "TunnelA", "TunnelB", "Other"):
            raise ValueError("Invalid terrain card")
        robot = self.robots[robot_id]
        if card == "Highland":
            robot.highland_at = self.now
        if ({robot.last_card, card} == {"TunnelA", "TunnelB"}
                and self.now - robot.last_card_at <= 3):
            robot.tunnel_at = self.now + 2
            card = "Other"
        robot.last_card, robot.last_card_at = card, self.now

    def fire(self, robot_id, target_id=None, damage=0, recognized=True):
        robot = self.robots[robot_id]
        heavy = robot_id % 100 == 1
        if target_id is not None and (target_id not in self.robots or team_of(robot_id) == team_of(target_id)):
            raise ValueError("Target must be a robot on the opposing team")
        if not isfinite(damage) or damage < 0:
            raise ValueError("Invalid projectile damage")
        if (not self.playing or robot.hp <= 0 or not robot.online or robot.weakened
                or robot.red_card or robot.heat_locked or robot.ammo <= 0
                or (heavy and not robot.assembled)):
            return 0
        robot.ammo -= 1
        robot.shots += 1
        if robot.first_shot is None:
            robot.first_shot = self.now
        if not recognized:
            return 0
        if heavy and not robot.upgraded:
            robot.upgraded = True
            robot.hp += 350
            robot.max_hp, robot.max_heat, robot.cooling, robot.speed = 450, 250, 66, 16.5
        robot.heat += 100 if heavy else 10
        self._check_heat(robot, heavy)
        if target_id is None:
            return 0
        dealt = self.damage(target_id, damage, robot_id)
        if self.duel:
            robot.hp = min(robot.max_hp, robot.hp + dealt * 0.5)
        return dealt

    def damage(self, robot_id, amount, source=0):
        robot = self.robots[robot_id]
        if not isfinite(amount) or amount < 0:
            raise ValueError("Invalid damage")
        if not self.playing or self.now < robot.invincible_until or (
                robot_id % 100 == 1 and not robot.assembled and robot.supply):
            return 0
        dealt = min(robot.hp, amount * (1 - robot.defense(self.now) / 100))
        robot.hp -= dealt
        if dealt and robot.first_hit is None:
            robot.first_hit = self.now
        if source in self.robots:
            self.robots[source].damage += dealt
            if source % 100 == 1:
                robot.large_injury += dealt
            else:
                robot.small_injury += dealt
        else:
            robot.other_injury += dealt
        if dealt and robot.hp == 0:
            robot.deaths += 1
            robot.respawn = 0
            robot.killer = source
            robot.heat = 0
            robot.heat_locked = robot.heat_permanent
            robot.supply = False
            self.event(1, f"{robot_id},{source}")
            if self.duel:
                self._settle_duel()
            else:
                team = team_of(robot_id)
                self.control[team] = max(0, self.control[team] - 10)
                self._comeback()
                if not self.control[team]:
                    self._settle_control()
        return dealt

    @staticmethod
    def _check_heat(robot, heavy):
        if robot.heat > robot.max_heat:
            robot.heat_locked = True
            robot.heat_permanent |= robot.heat > robot.max_heat + (200 if heavy else 100)

    def penalty(self, robot_id, kind, seconds=10):
        robot = self.robots[robot_id]
        if not isfinite(seconds) or seconds < 0:
            raise ValueError("Invalid penalty duration")
        if kind == "heat":
            robot.heat = max(robot.heat, robot.max_heat + 1, robot.cooling * seconds)
            robot.heat_locked = True
        elif kind == "severe_heat":
            robot.heat = max(robot.heat, robot.max_heat + (201 if robot_id % 100 == 1 else 101))
            self._check_heat(robot, robot_id % 100 == 1)
        elif kind == "yellow":
            robot.yellow_cards += 1
            robot.yellow_until = max(self.now, robot.yellow_until) + seconds
            if robot.yellow_cards >= 3:
                robot.red_card = True
        elif kind == "red":
            robot.red_card = True
        else:
            raise ValueError("Invalid penalty")

    def event(self, event_id, param=""):
        if not 1 <= event_id <= 16:
            raise ValueError("Event ID must be 1–16")
        self.events.append((event_id, str(param)))

    def _settle(self, red, blue, reason):
        self.result = "red" if red > blue else "blue" if blue > red else "draw"
        self.reason = reason if self.result != "draw" else "draw"
        self.stage = 5

    def _settle_control(self):
        self._settle(self.control["red"], self.control["blue"], "control")

    def _settle_duel(self):
        red, blue = self.robots[3], self.robots[103]
        if min(red.hp, blue.hp) == 0:
            self._settle(red.hp, blue.hp, "destroyed")
        elif red.hp != blue.hp:
            self._settle(red.hp, blue.hp, "remaining_hp")
        elif red.first_hit != blue.first_hit:
            no_hit = float("inf")
            self._settle(red.first_hit if red.first_hit is not None else no_hit,
                         blue.first_hit if blue.first_hit is not None else no_hit, "first_hit")
        elif red.hp == red.max_hp and blue.hp == blue.max_hp and red.shots != blue.shots:
            self._settle(red.shots, blue.shots, "shot_count")
        elif red.hp == red.max_hp and blue.hp == blue.max_hp and red.first_shot != blue.first_shot:
            no_shot = float("inf")
            self._settle(-(red.first_shot if red.first_shot is not None else no_shot),
                         -(blue.first_shot if blue.first_shot is not None else no_shot), "first_shot")
        else:
            self._settle(0, 0, "draw")

    def snapshot(self):
        return {
            "ruleset": self.ruleset, "stage": self.stage, "paused": self.paused,
            "remaining": self.remaining if self.stage >= 4 else self.stage_remaining,
            "control": dict(self.control), "balance": dict(self.balance),
            "zones": {name: asdict(zone) for name, zone in self.zones.items()},
            "robots": {robot_id: asdict(robot) for robot_id, robot in self.robots.items()},
            "result": self.result, "reason": self.reason,
        }
