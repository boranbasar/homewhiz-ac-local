import asyncio, sys
from aioesphomeapi import APIClient, ClimateMode, ClimateFanMode, ClimateSwingMode, ClimatePreset
async def main():
    c=APIClient('127.0.0.1',6053,None)
    await c.connect(login=True)
    ents,_=await c.list_entities_services()
    key=[e for e in ents if e.object_id=='air_conditioner' or getattr(e,'name','')=='Air Conditioner'][0].key
    states=[]
    c.subscribe_states(lambda s: states.append(s))
    await asyncio.sleep(9)
    steps=[dict(mode=ClimateMode.COOL,target_temperature=24),dict(fan_mode=ClimateFanMode.LOW),dict(swing_mode=ClimateSwingMode.VERTICAL),dict(preset=ClimatePreset.BOOST),dict(preset=ClimatePreset.NONE),dict(mode=ClimateMode.DRY),dict(mode=ClimateMode.OFF)]
    for st in steps:
        print('CMD',st,flush=True); c.climate_command(key,**st); await asyncio.sleep(2)
    await asyncio.sleep(10)
    for s in states:
        if getattr(s,'key',None)==key: last=s
    print('FINAL',last,flush=True)
    await c.disconnect()
asyncio.run(main())
