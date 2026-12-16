/*
    Copyright (C) 2005-2007 Tom Beaumont

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
*/


struct LevelInfo{
	int hintID;
	const char *file, *name;
} levelNames[] = {

/* TRANSLATORS: The following strings (in level_list.h) are level names, which
   should give (in a humerous way) the player an indication about this level. */
{0,		"map_maybe\\map.lev",						_("  地图"),},
{0,		"0_green\\asymmetrix.lev",					_("  轨道"),},
{0,		"0_green\\hive.lev",						_("  蜂巢"),},
{0,		"0_green\\there and back.lev",				_("  往返"),},
{0,		"0_green\\triangular.lev",					_("  三角"),},
{0,		"1_trampoline\\01.lev",						_("  小岛"),},
{0,		"1_trampoline\\01_b.lev",					_("  岛屿变奏"),},
{0,		"1_trampoline\\archipeligo.lev",			_("  群岛"),},
{0,		"1_trampoline\\arrow.lev",					_("  风向标"),},
{0,		"1_trampoline\\Bridges.lev",				_("  桥梁"),},
{0,		"1_trampoline\\explorer.lev",				_("  探险者"),},
{0,		"1_trampoline\\test_trampoline.lev",		_("  弹跳格"),},
{0,		"2_greendoor\\Loopy.lev",					_("  非绳结"),},
{0,		"2_greendoor\\more mountain.lev",			_("  又一座山"),},
{0,		"2_greendoor\\Mountain.lev",				_("  一座山"),},
{0,		"2_greendoor\\test_green_gate.lev",			_("  绿墙"),},
{0,		"2_greendoor\\winding order.lev",			_("  蜿蜒秩序"),},
{0,		"2005_11_15\\boating.lev",					_("  租船"),},
{0,		"2005_11_15\\ferry.lev",					_("  摆渡"),},
{0,		"2005_11_15\\HUB.LEV",						_("  交通枢纽"),},
{0,		"2005_11_15\\learn lift.lev",				_("  升降台"),},
{0,		"2005_11_15\\leftovers.lev",				_("  残羹"),},
{0,		"2005_11_15\\lumpy.lev",					_("  找回弹跳"),},
{0,		"2005_11_15\\rolling hexagons.lev",			_("  滚动的六边形"),},
{0,		"2005_11_15\\telephone.lev",				_("  电话"),},
{0,		"2005_11_16\\breakthrough.lev",				_("  突破"),},
{0,		"2005_11_19\\aa.lev",						_("  激光安全"),},
{0,		"2005_11_19\\branches.lev",					_("  分岔路"),},
{0,		"2005_11_19\\one way up.lev",				_("  只能向上"),},
{0,		"2005_11_19\\outposts.lev",					_("  前哨"),},
{0,		"2005_11_19\\turntables.lev",				_("  环岛"),},
{0,		"2005_11_19\\two fish.lev",					_("  两条鱼"),},
{0,		"3_2hitfloor\\all wound up.lev",			_("  上紧发条"),},
{0,		"3_2hitfloor\\collapse2.lev",				_("  加固格子"),},
{0,		"3_2hitfloor\\Island.lev",					_("  孤岛"),},
{0,		"3_2hitfloor\\more stripes.lev",			_("  更多条纹"),},
{0,		"3_2hitfloor\\Stripey.lev",					_("  条纹"),},
{0,		"3_2hitfloor\\test_2hit_floor.lev",			_("  一二一二"),},
{0,		"3_2hitfloor\\Turtle.lev",					_("  乌龟"),},
{0,		"3_2hitfloor\\Wand.lev",					_("  魔杖"),},
{0,		"4_gun\\deathtrap.lev",						_("  死亡陷阱"),},
{0,		"4_gun\\eagerness.lev",						_("  急切"),},
{0,		"4_gun\\gun platform.lev",					_("  炮台"),},
{0,		"4_gun\\Nucleus.lev",						_("  核心"),},
{0,		"4_gun\\Sniper.lev",						_("  狙击手"),},
{0,		"4_gun\\snowflake 2.lev",					_("  致命雪花"),},
{0,		"4_gun\\snowflake.lev",						_("  雪花"),},
{0,		"4_gun\\Test_gun.lev",						_("  激光格"),},
{0,		"4_gun\\trigger happy.lev",					_("  手快枪"),},
{0,		"5_spinner\\lure.lev",						_("  诱饵"),},
{0,		"5_spinner\\Maxe.lev",						_("  迷宫"),},
{0,		"5_spinner\\Motion.lev",					_("  晕动症"),},
{0,		"5_spinner\\preperation mk 3.lev",			_("  全靠准备"),},
{0,		"5_spinner\\revolver cannon.lev",			_("  左轮炮"),},
{0,		"5_spinner\\small cog.lev",					_("  小齿轮"),},
{0,		"5_spinner\\Sprocket.lev",					_("  链轮"),},
{0,		"5_spinner\\switch.lev",					_("  开关"),},
{0,		"5_spinner\\test_spinner.lev",				_("  旋转格"),},
{0,		"5_spinner\\three more ways.lev",			_("  再多三条路"),},
{0,		"5_spinner\\three ways mk 2.lev",			_("  三条路"),},
{0,		"6_ice\\oo.lev",							_("  请安全滑行"),},
{0,		"6_ice\\refraction.lev",					_("  折射"),},
{0,		"6_ice\\route finder.lev",					_("  找路"),},
{0,		"6_ice\\slippy.lev",						_("  打滑困境"),},
{0,		"7_item\\crooked.lev",						_("  歪斜"),},
{0,		"7_item\\green honey.lev",					_("  绿蜜"),},
{0,		"7_item\\kx.lev",							_("  小心为上"),},
{0,		"7_item\\radioactive ice.lev",				_("  放射性冰"),},
{0,		"7_item\\slider.lev",						_("  职业滑手"),},
{0,		"7_item\\spinners mk2.lev",					_("  旋转格 II"),},
{0,		"7_item\\spinners.lev",						_("  旋转格"),},
/* TRANSLATORS: There is a special kind of pickup, which will turn ice
   plates into "normal" plates (you won't slip on them). So the name
   is (probably) related to "Make less slippery". */
{0,		"7_item\\test_ice.lev",						_("  去滑"),},
{0,		"7_item\\tt.lev",							_("  三角网"),},
{0,		"7_item\\Wheel.lev",						_("  车轮"),},
{0,		"8_item2\\finishing strike.lev",			_("  最后一击"),},
{0,		"8_item2\\p2.lev",							_("  大跳"),},
{0,		"8_item2\\wave cannon.lev",					_("  波动炮"),},
{0,		"9_boat\\clearance.lev",					_("  净空"),},
{0,		"9_boat\\floating.lev",						_("  漂浮"),},
{0,		"9_boat\\forced fire.lev",					_("  被迫开火"),},
{0,		"9_boat\\no swimming allowed.lev",			_("  禁止游泳"),},
{0,		"a.lev",									_("  轻量举升"),},
{0,		"A_Lift\\house.lev",						_("  房屋"),},
{0,		"A_Lift\\hunting.lev",						_("  狩猎"),},
{0,		"A_Lift\\Lifting.lev",						_("  更多举升"),},
{0,		"A_Lift\\opportunist_mini.lev",				_("  机会主义"),},
{0,		"A_Lift\\test_lift.lev",					_("  拆除"),},
{0,		"A_Lift\\upper.lev",						_("  上层"),},
{0,		"b.lev",									_("  当心反馈循环"),},
{0,		"B_Builder\\airlock ending.lev",			_("  小有建设"),},
{0,		"B_Builder\\overbuild.lev",					_("  过度建造"),},
{0,		"B_Builder\\reversing space.lev",			_("  反转空间"),},
{0,		"B_Builder\\test_builder.lev",				_("  自断后路"),},
{0,		"c.lev",									_("  陌生的地方"),},
{0,		"commute.lev",								_("  通勤"),},
{0,		"d.lev",									_("  需要弹跳"),},
{0,		"de-icing.lev",								_("  取物任务"),},
{0,		"e.lev",									_("  激光手术"),},
{0,		"ice intro.lev",							_("  冰格"),},
{0,		"icy road.lev",								_("  冰路"),},
{0,		"invertor.lev",								_("  反转"),},

{0,		"_20",										_("  通关 __ 关即可解锁")},
{0,		"_35",										_("  通关 __ 关即可解锁")},
{0,		"_55",										_("  通关 __ 关即可解锁")},
{0,		"_75",										_("  通关 __ 关即可解锁")},
{0,		"_90",										_("  通关 __ 关即可解锁")},

};
