from build123d import *

# Kinetic Carrier PCB Rev A — 3D Mechanical Envelope (mm)
# Parametric dimensions matched to hardware/README.md (26 x 44 x 1.6 mm fits standard grip frames)
PCB_W = 26.0
PCB_L = 44.0
PCB_T = 1.6
CORNER_R = 1.5
M2_HOLE_R = 1.1

# Seeed Studio XIAO ESP32-C6 (21.0 x 17.5 mm)
XIAO_W = 17.5
XIAO_L = 21.0
XIAO_T = 1.2
XIAO_Y = 9.5  # Y: [-1.0, +20.0]


def placed_box(w, l, h, x, y, z0, fillet_r=0.0):
    b = Box(w, l, h, align=(Align.CENTER, Align.CENTER, Align.MIN))
    if fillet_r > 0:
        b = fillet(b.edges().filter_by(Axis.Z), radius=fillet_r)
    return Pos(x, y, z0) * b


# 1. Carrier PCB with rounded corners and 2x M2 NPTH mounting holes (top corners clear of XIAO)
with BuildPart() as pcb_bp:
    with BuildSketch():
        RectangleRounded(PCB_W, PCB_L, CORNER_R)
    extrude(amount=PCB_T)
    with Locations((-10.8, 19.2), (10.8, 19.2)):
        Cylinder(radius=M2_HOLE_R, height=PCB_T + 1.0, mode=Mode.SUBTRACT)
pcb = pcb_bp.part
pcb.label = "carrier_pcb_26x44"

# 2. XIAO ESP32-C6 sitting on 1.5 mm headers/castellations + RF shield + USB-C shell
xiao_standoff_h = 1.5
standoff_l = placed_box(1.5, 17.0, xiao_standoff_h, -7.8, XIAO_Y, PCB_T)
standoff_l.label = "xiao_header_left"
standoff_r = placed_box(1.5, 17.0, xiao_standoff_h, 7.8, XIAO_Y, PCB_T)
standoff_r.label = "xiao_header_right"

xiao_z = PCB_T + xiao_standoff_h
xiao_pcb = placed_box(XIAO_W, XIAO_L, XIAO_T, 0.0, XIAO_Y, xiao_z, fillet_r=0.8)
xiao_pcb.label = "xiao_esp32c6_pcb"

xiao_shield = placed_box(12.2, 12.2, 1.8, 0.0, XIAO_Y - 2.6, xiao_z + XIAO_T)
xiao_shield.label = "esp32c6_rf_shield"

usb_c = placed_box(8.9, 7.3, 3.2, 0.0, XIAO_Y + XIAO_L / 2.0 - 2.2, xiao_z + XIAO_T, fillet_r=0.6)
usb_c.label = "usb_c_receptacle"

# 3. JST Connectors (all seated flat on Z = PCB_T, zero overlaps)
j1_bat = placed_box(7.9, 4.5, 6.0, -7.2, -18.2, PCB_T)
j1_bat.label = "J1_JST_PH_2P_LIPO"

j2_sol = placed_box(6.0, 3.5, 4.5, 7.6, -18.2, PCB_T)
j2_sol.label = "J2_JST_ZH_2P_SOLENOID"

j3_eye = placed_box(9.0, 3.5, 4.5, -6.5, -12.2, PCB_T)
j3_eye.label = "J3_JST_ZH_4P_EYES"

j4_trig = placed_box(7.5, 3.5, 4.5, 6.8, -12.2, PCB_T)
j4_trig.label = "J4_JST_ZH_3P_TRIGGER"

j5_oled = placed_box(9.0, 3.5, 4.5, -6.5, -6.2, PCB_T)
j5_oled.label = "J5_JST_ZH_4P_OLED_OPT"

# 4. Solenoid driver & optional Variant B MT3608 boost envelope
c6_bulk = Pos(0.8, -18.2, PCB_T) * Cylinder(
    radius=2.5, height=5.4, align=(Align.CENTER, Align.CENTER, Align.MIN)
)
c6_bulk.label = "C6_bulk_cap"

l1_boost = placed_box(4.0, 4.0, 1.8, 1.6, -5.8, PCB_T)
l1_boost.label = "L1_MT3608_4u7_VAR_B"

q1_fet = placed_box(2.9, 2.4, 1.1, 0.2, -12.2, PCB_T)
q1_fet.label = "Q1_AO3400A"

bz1_piezo = Pos(8.2, -5.8, PCB_T) * Cylinder(
    radius=2.5, height=2.5, align=(Align.CENTER, Align.CENTER, Align.MIN)
)
bz1_piezo.label = "BZ1_piezo_5mm"

# 5. Controls on PCB edges clear of XIAO
sw1_lock = placed_box(2.8, 6.8, 2.2, 10.8, 8.0, PCB_T)
sw1_lock.label = "SW1_tourney_lock"

sw2_pwr = placed_box(3.0, 4.2, 1.8, -10.8, 8.0, PCB_T)
sw2_pwr.label = "SW2_power_btn"

result = Compound(children=[
    pcb, standoff_l, standoff_r, xiao_pcb, xiao_shield, usb_c,
    j1_bat, j2_sol, j3_eye, j4_trig, j5_oled,
    c6_bulk, l1_boost, q1_fet, bz1_piezo, sw1_lock, sw2_pwr,
])
