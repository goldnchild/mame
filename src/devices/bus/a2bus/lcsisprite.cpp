// license:BSD-3-Clause
// copyright-holders:R. Belmont, Golden Child
/*********************************************************************

    lcsisprite.cpp

    LCSI Sprite logo card for the Apple II

    further progress needs a dump of the 2k rom to work properly

    hardcoded to Apple slot #2

    C0nx map:
    0 - TMS9918 VDP vram read
    1 - TMS9918 VDP vram write
    2 - TMS9918 VDP register read
    3 - TMS9918 VDP register write
    8 - read = disable INH
    C - read = enable INH

    tms9918 memory map usage:
      0000 pattern bitmaps
      1800 nametable
      1c00 bitmaps for font (characters 0-127)
      2000 color table
      3800 sprite pattern
      3f00 sprite attribute table

    6144 bytes for the bitmap (8 pixels per byte)
    6144 bytes for the color (8 pixels per color byte)
    2048 bytes for the sprites
    2048 bytes for the character bitmaps
    16384 total

    (sprite pattern overlaps attribute table (sprite 0xe0-0xec)
    sprite F0 is used as a blank sprite F0 treated as empty (filled with 0)
    32 sprites at 16x16 (32 bytes per sprite)
    64 sprite shapes
    shape 0 to 31 are various shapes
    shapes 32 to 55 are 24 different turtle direction images 6 per quadrant, sprite 0x80 to 0xdc

    sprite attribute table:
    57 78 is the middle of the screen
    f0 is the "hidden" empty sprite
    0c is the color

     3F00  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F10  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F20  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F30  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F40  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F50  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F60  57 78 F0 0C 57 78 F0 0C 57 78 F0 0C 57 78 F0 0C   Wxp.Wxp.Wxp.Wxp.
     3F70  57 78 F0 0C 57 78 F0 0C DC 00 F0 00 DC 00 F0 00   Wxp.Wxp.\.p.\.p.

f = io.open("lcsitmsdump.bin","w")
for i=0,0x3fff do f:write(string.char (manager.machine.devices[":sl2:lcsisprite:tms"].spaces["vram"]:read_u8(i))) end
f:close()

function tapfunc(a,b) print (a,b,"PC="..emu.item(manager.machine.devices[":maincpu"].items["0/m_PC"]):read()) end
manager.machine.devices[":sl2:lcsisprite:tms"].spaces["vram"]:install_write_tap(0x0, 0x20, "tapfunc",tapfunc)

--function eachframe()

manager.machine.devices[":sl2:lcsisprite:tms"].spaces["vram"]:write_u8(0x3f00 + 2, 0) -- set shape to 0

-- 0 is transparent
-- e is grey
-- f is white

function alldirs()
for i=0,30 do
speed = 32 * 1.0
ang = (math.pi * 2) / 32 * i
x = math.cos(ang) * speed
y = math.sin(ang) * speed
xvel = math.floor(math.abs(x))
if x < 0 then xvel = 0x10000 - xvel end
yvel = math.floor(math.abs(y))
if y < 0 then yvel = 0x10000 - yvel end
manager.machine.devices[":sl2:lcsisprite:tms"].spaces["vram"]:write_u8(0x3f00 + i*4 + 2, i * 4)  -- sprite shape
manager.machine.devices[":sl2:lcsisprite:tms"].spaces["vram"]:write_u8(0x3f00 + i*4 + 3, i%16)  -- sprite color
manager.machine.devices[":maincpu"].spaces["program"]:write_u8(0x680+4*i + 0, yvel & 0xff)
manager.machine.devices[":maincpu"].spaces["program"]:write_u8(0x680+4*i + 2, yvel >> 8)
manager.machine.devices[":maincpu"].spaces["program"]:write_u8(0x680+4*i + 1, xvel & 0xff)
manager.machine.devices[":maincpu"].spaces["program"]:write_u8(0x680+4*i + 3, xvel >> 8)
manager.machine.devices[":maincpu"].spaces["program"]:write_u8(0x780+4*i + 2, (i%16 << 4) | 1) -- trail color
end
end
alldirs()


    interrupt routine to update tms sprites

680
700
780

680 velocity table
0,2 y velocity
1,3 x velocity

     0680  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     0690  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06A0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06B0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06C0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06D0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06E0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00   ................
     06F0  00 00 00 00 00 00 00 00 02 00 00 00 00 00 00 00   ................

700
offset 2 = 0x57 = 87 = y
offset 3 = 0x78 = 120 = x

     0700  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0710  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0720  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0730  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0740  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0750  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0760  00 00 57 78 00 00 57 78 00 00 57 78 00 00 57 78   ..Wx..Wx..Wx..Wx
     0770  00 00 57 78 00 00 57 78 00 00 00 00 00 00 00 00   ..Wx..Wx........

offset 0,1 = countdown timer to stop sprite velocity
offset 2 = 0xC1 = color C  trail on/off

     0780  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     0790  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07A0  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07B0  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07C0  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07D0  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07E0  00 00 C1 80 00 00 C1 80 00 00 C1 80 00 00 C1 80   ..A...A...A...A.
     07F0  00 00 C1 80 00 00 C1 80 00 00 00 00 00 00 00 00   ..A...A.........

*********************************************************************/

#include "emu.h"
#include "screen.h"
#include "lcsisprite.h"

#include "video/tms9928a.h"

namespace {

/***************************************************************************
    PARAMETERS
***************************************************************************/

#define TMS_TAG "tms"
#define SCREEN_TAG "screen"

//**************************************************************************
//  TYPE DEFINITIONS
//**************************************************************************

class a2bus_lcsisprite_device:
	public device_t,
	public device_a2bus_card_interface
{
public:
	// construction/destruction
	a2bus_lcsisprite_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	a2bus_lcsisprite_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

	// overrides of standard a2bus slot functions
	virtual uint8_t read_c0nx(uint8_t offset) override;
	virtual void write_c0nx(uint8_t offset, uint8_t data) override;
	virtual void reset_from_bus() override;

private:
	void tms_irq_w(int state);

	required_device<tms9918a_device> m_tms;

	int m_track[2][16] = {0};  // use this to track reads and writes in c0nx space to see usage
	void trackprint()
	{
		// rC0A0=1a48 rC0A2=3be rC0A8=6 rC0Ac=4 wC0A1=4310 wC0A3=3820
		for(int j=0;j<2;j++) for (int i=0;i<16;i++)
			if (m_track[j][i]) printf("%sC0A%x=%x ", j  ? "w" : "r",i,m_track[j][i]);
		printf("\n");
	}
};

//-------------------------------------------------
//  device_add_mconfig - add device configuration
//-------------------------------------------------

void a2bus_lcsisprite_device::device_add_mconfig(machine_config &config)
{
	TMS9918A(config, m_tms, XTAL(10'738'635)).set_screen(SCREEN_TAG);
	m_tms->set_vram_size(0x4000); // 16k of VRAM
	m_tms->int_callback().set(FUNC(a2bus_lcsisprite_device::tms_irq_w));
	SCREEN(config, SCREEN_TAG);//, SCREEN_TYPE_RASTER);
}

//**************************************************************************
//  LIVE DEVICE
//**************************************************************************

a2bus_lcsisprite_device::a2bus_lcsisprite_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	a2bus_lcsisprite_device(mconfig, A2BUS_LCSISPRITE, tag, owner, clock)
{
}

a2bus_lcsisprite_device::a2bus_lcsisprite_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, type, tag, owner, clock),
	device_a2bus_card_interface(mconfig, *this),
	m_tms(*this, TMS_TAG)
{
}

//-------------------------------------------------
//  device_start - device-specific startup
//-------------------------------------------------

void a2bus_lcsisprite_device::device_start()
{
}

void a2bus_lcsisprite_device::device_reset()
{
}

void a2bus_lcsisprite_device::reset_from_bus()
{
}


uint8_t a2bus_lcsisprite_device::read_c0nx(uint8_t offset)
{
	m_track[0][offset]++;
	trackprint();

	switch (offset)
	{
		case 0:
			return m_tms->vram_read();
		case 2:
			return m_tms->register_read();
		case 8:
			printf("C0A8 READ, deactivate INH at %s\n",machine().describe_context().c_str());
			return 0;
		case 0xc:
			printf("C0AC READ, activate INH at %s\n",machine().describe_context().c_str());
			return 0;

	}
	return 0;
	return 0xff;
}

void a2bus_lcsisprite_device::write_c0nx(uint8_t offset, uint8_t data)
{

	m_track[1][offset]++;
	trackprint();

	switch (offset)
	{
		case 1:
			m_tms->vram_write(data);
			break;
		case 3:
			m_tms->register_write(data);
			break;
	}
}

void a2bus_lcsisprite_device::tms_irq_w(int state)
{
	if (state)
		raise_slot_irq();
	else
		lower_slot_irq();
}

} // anonymous namespace


//**************************************************************************
//  GLOBAL VARIABLES
//**************************************************************************

DEFINE_DEVICE_TYPE_PRIVATE(A2BUS_LCSISPRITE, device_a2bus_card_interface, a2bus_lcsisprite_device, "a2lcsisprite", "LCSI Sprite Logo Card")
