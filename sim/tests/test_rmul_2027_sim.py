"""protoc 29.3 descriptor export uses the runtime-neutral Python builder."""
import struct
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

import robomaster_2027_pb2 as wire
from server.mqtt_publisher import MQTTPublisher, RMUL_UPLINKS
from server.rmul_2027_engine import RULESETS, Rmul2027Engine
from server.video_streamer import VideoStreamer


class RmulEngineTest(unittest.TestCase):
    def create(self, duel=False, start=True):
        engine = Rmul2027Engine(RULESETS[2 if duel else 1])
        if start:
            engine.start()
        return engine

    def test_zones_freeze_decay_and_comeback(self):
        engine = self.create()
        self.assertEqual(engine.remaining, 300)
        engine.set_zone("Center", "red", True)
        engine.tick(4)
        self.assertEqual(engine.zones["Center"].progress["red"], 4)
        engine.set_zone("Center", "blue", True)
        engine.tick(1)
        self.assertEqual(engine.zones["Center"].progress["red"], 4)
        engine.set_zone("Center", "blue", False)
        engine.tick(1)
        self.assertEqual(engine.zones["Center"].owner, "red")
        self.assertEqual(engine.control["blue"], 599)
        engine.set_zone("Center", "red", False)
        engine.tick(5)
        self.assertIsNone(engine.zones["Center"].owner)
        self.assertEqual(engine.control["blue"], 595)
        for name in engine.zones:
            engine.set_zone(name, "red", True)
        engine.tick(150)
        self.assertEqual(engine.grants["blue"], {200, 400})
        self.assertEqual(engine.balance["blue"] - engine.balance["red"], 400)
        engine.tick(10)
        self.assertEqual(engine.balance["blue"] - engine.balance["red"], 400)

    def test_income_assembly_supply_and_performance(self):
        engine = self.create(start=False)
        heavy, infantry, sentry = (engine.robots[i] for i in (1, 3, 7))
        self.assertEqual((infantry.hp, infantry.cooling, sentry.hp, sentry.ammo), (350, 24, 400, 750))
        self.assertTrue(engine.select_performance(3, shooter=2, chassis=2))
        self.assertEqual((infantry.hp, infantry.power, infantry.max_heat, infantry.cooling), (300, 90, 230, 14))
        engine.start()
        self.assertFalse(engine.select_performance(3, chassis=1))
        engine.tick(1)
        self.assertEqual(engine.balance["red"], 200)
        self.assertFalse(engine.exchange(3, 1, 10))
        for i in (1, 3, 7):
            engine.set_supply(i, True)
        self.assertTrue(engine.exchange(3, 1, 10))
        self.assertTrue(engine.exchange(1, 2, 2))
        self.assertFalse(engine.exchange(7, 1, 10))
        self.assertEqual((engine.balance["red"], infantry.ammo, heavy.ammo), (170, 10, 2))
        self.assertTrue(engine.assemble(1))
        engine.fire(1, recognized=False)
        self.assertEqual(heavy.max_hp, 100)
        engine.fire(1)
        self.assertEqual((heavy.hp, heavy.power, heavy.max_heat, heavy.cooling, heavy.speed),
                         (450, 50, 250, 66, 16.5))
        engine.tick(240)
        self.assertEqual(engine.total_gold["red"], 1200)

    def test_respawn_weakness_and_terrain(self):
        engine = self.create()
        robot = engine.robots[3]
        engine.damage(3, 500)
        self.assertEqual(engine.control["red"], 590)
        engine.tick(4.9)
        self.assertEqual(robot.hp, 0)
        engine.tick(0.1)
        self.assertEqual(robot.hp, 70)
        self.assertTrue(robot.weakened)
        self.assertEqual(robot.invincible_until, 35)
        engine.tick(30)
        self.assertTrue(robot.weakened)
        engine.set_supply(3, True)
        self.assertFalse(robot.weakened)
        self.assertEqual(robot.invincible_until, 0)
        engine.set_supply(3, False)
        engine.damage(3, 500)
        engine.tick(10)
        self.assertEqual(robot.hp, 70)
        engine.set_supply(3, True)
        engine.set_supply(3, False)
        engine.card(3, "Highland")
        self.assertEqual(engine.damage(3, 40), 30)
        engine.tick(2)
        self.assertEqual(robot.defense(engine.now), 0)
        engine.card(3, "TunnelA")
        engine.tick(3)
        engine.card(3, "TunnelB")
        self.assertEqual(robot.cooling_multiplier(engine.now), 1)
        engine.tick(2)
        self.assertEqual(robot.cooling_multiplier(engine.now), 1.5)
        engine.tick(60)
        self.assertEqual(robot.cooling_multiplier(engine.now), 1)

    def test_penalty_expiry_and_red_card(self):
        engine = self.create(duel=True)
        robot = engine.robots[3]
        engine.penalty(3, "heat", 8)
        self.assertEqual(engine.fire(3, 103, 10), 0)
        engine.tick(8)
        self.assertFalse(robot.heat_locked)
        engine.penalty(3, "severe_heat")
        engine.tick(20)
        self.assertTrue(robot.heat_locked)
        for _ in range(3):
            engine.penalty(103, "yellow")
        self.assertTrue(engine.robots[103].red_card)
        engine.reset()
        self.assertFalse(engine.robots[103].red_card)

    def test_duel_parameters_pause_and_healing(self):
        engine = self.create(duel=True, start=False)
        robot = engine.robots[3]
        self.assertEqual((engine.duration, robot.hp, robot.power, robot.max_heat,
                          robot.cooling, robot.speed, robot.ammo), (120, 200, 120, 80, 12, 25, 200))
        engine.start(countdown=True)
        self.assertEqual(engine.fire(3, 103, 100), 0)
        engine.tick(5)
        engine.damage(3, 40)
        self.assertEqual(engine.fire(3, 103, 60), 60)
        self.assertEqual(robot.hp, 190)
        engine.fire(3, 103, 40)
        self.assertEqual(robot.hp, 200)
        engine.pause()
        engine.tick(15)
        self.assertEqual(engine.remaining, 120)
        engine.resume()
        engine.tick(120)
        self.assertEqual((engine.remaining, engine.stage, engine.result, engine.reason), (0, 5, "red", "remaining_hp"))

    def test_duel_resolution_branches(self):
        engine = self.create(duel=True)
        engine.fire(3, 103, 200)
        self.assertEqual((engine.result, engine.reason), ("red", "destroyed"))
        for expected, setup in (
            (("blue", "first_hit"), lambda e: (e.damage(3, 25), e.tick(1), e.damage(103, 25))),
            (("red", "shot_count"), lambda e: e.fire(3)),
            (("red", "first_shot"), lambda e: (e.fire(3), e.tick(1), e.fire(103))),
            (("draw", "draw"), lambda e: None),
        ):
            with self.subTest(expected=expected):
                engine.reset()
                engine.start()
                setup(engine)
                engine.tick(120)
                self.assertEqual((engine.result, engine.reason), expected)


class RmulTransportTest(unittest.TestCase):
    def setUp(self):
        self.engine = Rmul2027Engine(RULESETS[1])
        with patch.object(MQTTPublisher, "_init_client"):
            self.publisher = MQTTPublisher(None, current_robot_id=3, rmul_engine=self.engine)
        self.publisher.connected = True
        self.publisher._publish = Mock()

    def incoming(self, message, dup=False):
        self.publisher._on_message(None, None, SimpleNamespace(
            topic=message.DESCRIPTOR.name, payload=message.SerializeToString(), dup=dup))

    def published(self, cls):
        name = cls.DESCRIPTOR.name
        return [cls.FromString(call.args[1]) for call in self.publisher._publish.call_args_list
                if call.args[0] == name]

    def test_uplink_and_downlink_representative_round_trips(self):
        commands = [
            wire.RobotPerformanceSelectionCommand(shooter=2),
            wire.KeyboardMouseControl(mouse_x=-2, keyboard_value=1),
            wire.CustomControl(data=b"\x00\xff"),
            wire.MapClickCmd(mode=1, type=4, ascii=81, robot_id=bytes((3, 0, 0, 0, 0, 0, 0)), map_x=2, map_y=1),
            wire.CommonCommand(cmd_type=1, param=10),
            wire.SentryCtrlCommand(command_id=7),
        ]
        for command in commands:
            with self.subTest(topic=command.DESCRIPTOR.name):
                self.assertEqual(RMUL_UPLINKS[command.DESCRIPTOR.name].FromString(command.SerializeToString()), command)
        self.incoming(commands[0])
        self.assertEqual(self.published(wire.RobotPerformanceSelectionSync)[-1].shooter, 2)
        self.engine.start(countdown=True)
        self.incoming(commands[1])
        self.assertIsNone(self.publisher.last_keyboard)
        self.engine.tick(6)
        self.engine.set_supply(3, True)
        for command in commands[1:]:
            self.incoming(command)
        self.incoming(commands[4], dup=True)
        self.publisher._publish_rmul_status()
        self.assertEqual(self.publisher.last_keyboard.mouse_x, -2)
        self.assertEqual(self.publisher.last_custom_control, b"\x00\xff")
        self.assertEqual(self.published(wire.MapClickInfo)[-1].map_x, 2)
        self.assertEqual(self.published(wire.SentryCtrlResult)[-1].result_code, 1)
        dynamic = self.published(wire.RobotDynamicStatus)[-1]
        self.assertEqual(dynamic.remaining_ammo, 10)
        self.assertFalse(dynamic.HasField("reserved"))
        units = self.published(wire.GlobalUnitStatus)[-1]
        self.assertEqual(list(units.robot_health), [100, 350, 0, 400] * 2)
        self.assertEqual((units.total_CP_ally, units.total_CP_enemy), (600, 600))
        self.assertTrue(units.HasField("outpost_R_health") and units.HasField("outpost_B_health"))
        self.publisher.current_robot_id = 1
        self.engine.assemble(1)
        self.publisher._publish_rmul_status()
        self.assertTrue(self.published(wire.RobotModuleStatus)[-1].modular_42mm)
        self.assertEqual(self.published(wire.Event)[-1].event_id, 16)

    def test_custom_block_payload_and_rate(self):
        with patch("server.mqtt_publisher.time.monotonic_ns", side_effect=(0, 0, 19_999_999, 20_000_000)):
            self.assertFalse(self.publisher.publish_custom_byte_block(bytes(301)))
            self.assertTrue(self.publisher.publish_custom_byte_block(bytes(300)))
            self.assertFalse(self.publisher.publish_custom_byte_block(bytes(1)))
            self.assertTrue(self.publisher.publish_custom_byte_block(b"again"))
        self.assertEqual([len(msg.data) for msg in self.published(wire.CustomByteBlock)], [300, 5])
        self.assertEqual(len(self.publisher._publish.call_args_list[0].args[1]), 303)

    def test_udp_fragment_budget(self):
        with patch("server.video_streamer.socket.socket") as sock:
            streamer = VideoStreamer(max_payload_size=1392)
            original = b"x" * 3700
            streamer._send_frame(original)
            packets = [call.args[0] for call in sock.return_value.sendto.call_args_list]
        self.assertEqual([len(packet) for packet in packets], [1400, 1400, 924])
        self.assertEqual([struct.unpack("!HHI", packet[:8]) for packet in packets],
                         [(0, i, len(original)) for i in range(3)])
        self.assertEqual(b"".join(packet[8:] for packet in packets), original)
