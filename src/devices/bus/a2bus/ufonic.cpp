// license:BSD-3-Clause
// copyright-holders:Golden Child
/*********************************************************************

    ufonic.cpp

    Implementation of the Ufonic speech card

*********************************************************************/

#include "emu.h"
#include "ufonic.h"

#include "cpu/m6502/m6500_1.h"
#include "sound/tms5220.h"
#include "speaker.h"


namespace {

/***************************************************************************
    PARAMETERS
***************************************************************************/

#define TMS5220_TAG "ufonic_tms5220"


//**************************************************************************
//  TYPE DEFINITIONS
//**************************************************************************

class a2bus_ufonic_device:
	public device_t,
	public device_a2bus_card_interface
{
public:
	// construction/destruction
	a2bus_ufonic_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

protected:
	a2bus_ufonic_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock);

	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	// overrides of standard a2bus slot functions
	virtual uint8_t read_c0nx(uint8_t offset) override;
	virtual void write_c0nx(uint8_t offset, uint8_t data) override;

	virtual uint8_t read_cnxx(uint8_t offset) override { return m_hoststatus; }       // CnXX - /IOSEL
	virtual void write_cnxx(uint8_t offset, uint8_t data) override { }

	virtual void reset_from_bus() override;

private:
	required_device<m6500_1_device> m_mcu;
	required_device<tms5220_device> m_tms5220;

	u8 m_ram[65536] = { 0 };
	u16 m_ramptr = 0;
	u8 m_hoststatus = 0;
	u8 m_pc = 0;
	u8 m_atn = 0;
	u8 m_dram_addr = 0;
	u8 m_dram = 0;
};


//-------------------------------------------------
//  device_add_mconfig - add device configuration
//-------------------------------------------------

/*
Port A (0x80)   8   DRAM data bus, bidirectional
Port B (0x81)   8   Host status flag and character output   character output
Port C (0x82)   8   Strobes and handshakes
Port D (0x83)   8   TMS5220 data bus D0 to D7, bidirectional   data_w, status_r

Port C:
Bit     Dir     Mask    Function
0   IN  0x01    Host attention or operator stop, active HIGH
1   OUT     0xfd    DRAM address counter clock
2   OUT     0xfb    /WS, TMS5220 write select    wsq_w
3   OUT     0xf7    DRAM read strobe
4   OUT     0xef    /RS, TMS5220 read select     rsq_w
5   OUT     0xdf    DRAM output enable and increment
6   IN  0x40    /INT from the TMS5220, buffer low  intq_r
7   IN  0x80    /READY from the TMS5220  readyq_r
*/

void a2bus_ufonic_device::device_add_mconfig(machine_config &config)
{
	M6500_1(config, m_mcu, 1_MHz_XTAL); // MPS 6500/1
	m_mcu->pa_in_cb().set([this]() -> u8
	//{ return m_ram[m_ramptr++]; });
	{ return m_dram; });
	m_mcu->pa_out_cb().set([this](u8 data) { m_dram_addr = data; });
	m_mcu->pb_out_cb().set([this](u8 data){ m_hoststatus = data;});
	m_mcu->pd_in_cb().set([this]() -> u8 { return m_tms5220->status_r(); });
	m_mcu->pd_out_cb().set([this](u8 data){ m_tms5220->data_w(data);});
	m_mcu->pc_out_cb().set([this](u8 data)
	{
		u8 last = m_pc; m_pc = data;
		if (BIT(last, 1) && !BIT(data, 1))
		{
			m_ramptr = m_dram_addr << 8;
		}
		if (BIT(last, 5) && !BIT(data, 5))
		{
			m_dram = m_ram[m_ramptr++];
		}
//      if (BIT(last, 5) && !BIT(data, 5))
//      {
//          m_dram = m_ram[m_ramptr++];
//      }
		m_tms5220->wsq_w(BIT(data, 2));
		m_tms5220->rsq_w(BIT(data, 4));
	});
	m_mcu->pc_in_cb().set([this]() -> u8
	{
		u8 static counter = 0;
		if (m_atn == 1) { counter ++;  if (counter > 10) {counter = 0;m_atn=0; }}
		u8 m_retval = 0;
		m_retval |= m_atn << 0;
		m_retval |= m_tms5220->intq_r() << 6;
		m_retval |= m_tms5220->readyq_r() << 7;
		return m_retval;
	});


	SPEAKER(config, "mono").front_center();

	TMS5220(config, m_tms5220, 640000).add_route(ALL_OUTPUTS, "mono", 1.0);
}

//**************************************************************************
//  LIVE DEVICE
//**************************************************************************

a2bus_ufonic_device::a2bus_ufonic_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	a2bus_ufonic_device(mconfig, A2BUS_UFONIC, tag, owner, clock)
{
}

a2bus_ufonic_device::a2bus_ufonic_device(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, uint32_t clock) :
	device_t(mconfig, type, tag, owner, clock),
	device_a2bus_card_interface(mconfig, *this),
	m_mcu(*this, "mcu"),

	m_tms5220(*this, TMS5220_TAG)
{
}

//-------------------------------------------------
//  device_start - device-specific startup
//-------------------------------------------------

void a2bus_ufonic_device::device_start()
{
	save_item(NAME(m_ram));
	save_item(NAME(m_ramptr));
	save_item(NAME(m_atn));
}

void a2bus_ufonic_device::device_reset()
{
}

void a2bus_ufonic_device::reset_from_bus()
{

}




uint8_t a2bus_ufonic_device::read_c0nx(uint8_t offset)
{
/*
Address     Dir     Function
$Cn00   R   Port B of the 6500/1, read straight through. 0x5F means idle
$C0n0   R/W     DRAM data, auto-incrementing
$C0n1   W   Rewind the DRAM address counter to 0
$C0n2   W   Reset the 6500/1
$C0n3   W   GO, raises the attention line the ROM polls as PC0
*/

	switch (offset)
	{
		case 0:
			return m_ram[m_ramptr++];
		case 1:
			return 0;
		case 2:
			return 0;
		case 3:
			return 0;
	}



	return 0xff;
}

void a2bus_ufonic_device::write_c0nx(uint8_t offset, uint8_t data)
{
/*
Address     Dir     Function
$Cn00   R   Port B of the 6500/1, read straight through. 0x5F means idle
$C0n0   R/W     DRAM data, auto-incrementing
$C0n1   W   Rewind the DRAM address counter to 0
$C0n2   W   Reset the 6500/1
$C0n3   W   GO, raises the attention line the ROM polls as PC0
*/
	printf("c0nx = %x = %x\n",offset,data);
	switch (offset)
	{
		case 0:
			m_ram[m_ramptr++] = data;
			break;
		case 1:
			m_ramptr = 0;
			break;
		case 2:
			break;
		case 3:
			m_atn = 1;
			break;
	}
}


ROM_START( ufonic )
	ROM_REGION( 0x800, "mcu", 0 )
	ROM_LOAD("ufonic-r6500.bin", 0x0000, 0x800, CRC(ed6c7444) SHA1(03d4bab661ff7aece2d8ac8febb96e4e39ac0ae8))
ROM_END


//-------------------------------------------------
//  rom_region - device-specific ROM region
//-------------------------------------------------

const tiny_rom_entry *a2bus_ufonic_device::device_rom_region() const
{
	return ROM_NAME( ufonic );
}


} // anonymous namespace


//**************************************************************************
//  GLOBAL VARIABLES
//**************************************************************************

DEFINE_DEVICE_TYPE_PRIVATE(A2BUS_UFONIC, device_a2bus_card_interface, a2bus_ufonic_device, "a2ufonic", "Jostens Ufonic Speech Card")
