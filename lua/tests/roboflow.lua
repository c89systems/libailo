local ailo=require('ailo')
local core=require('ailo.core')
local function ok(v,e)assert(v,e and (e.code..': '..e.message));return v end
local function fails(code,fn)local v,e=fn();assert(not v and e.code==code,tostring(e and e.code));return e end
local function transport(begin)
  local t={chunks={},aborts=0,finishes=0}
  function t:begin(h)self.headers=h;if begin then begin(h)end end
  function t:write(s)self.chunks[#self.chunks+1]=s end
  function t:finish()self.finishes=self.finishes+1 end
  function t:abort()self.aborts=self.aborts+1 end
  return t
end
local function native_config(models)
  return {models=models,max_body_bytes=0,max_target_bytes=0,max_images=0,max_decoded_bytes=0,max_response_bytes=0,resolver_timeout_ms=0}
end
local request={method='GET',target='/info'}
do
  local h=ok(ailo.new_roboflow_handler())
  local t=transport()
  local info=ok(h:handle(request,t));assert(info.completed and t.headers.status==200 and t.finishes==1)
  assert(table.concat(t.chunks):find('"name":"libailo"',1,true))
  local marker={message='original callback error'}
  t=transport();t.write=function()error(marker)end
  local e=fails('sink_failed',function()return h:handle(request,t)end)
  assert(e.cause==marker and e.info.aborted and t.aborts==1 and t.finishes==0)
  t=transport(function()
    fails('busy',function()return h:close()end)
    fails('busy',function()return h:handle(request,transport())end)
    collectgarbage('collect')
  end)
  ok(h:handle(request,t))
  t=transport();t.write=function()return false end
  fails('cancelled',function()return h:handle(request,t)end);assert(t.aborts==1)
  ok(h:cancel());ok(h:handle(request,transport()));ok(h:close());ok(h:close())
  fails('invalid_argument',function()return h:handle(request,transport())end)
end
local path=assert(arg[1])
local f=assert(io.open(path,'wb'));assert(f:write('GGUF'..string.char(3)..string.rep('\0',19)));assert(f:close())
do
  local c=ok(ailo.new_vision_rfdetr{source={local_path=path},lazy=true})
  local config=native_config({{model_id='fixture/1',context=c._native}})
  config.max_body_bytes=nil
  setmetatable(config,{
    __index=function(_,key)if key=='max_body_bytes' then ok(c:close());return 0 end end
  })
  fails('invalid_argument',function()return core.new_roboflow_handler(config)end)
end
do
  local c=ok(ailo.new_vision_rfdetr{source={local_path=path},lazy=true})
  local binding=setmetatable({context=c._native},{
    __index=function(_,key)if key=='model_id' then return string.rep('a',64)..'/1'end end
  })
  local h=ok(core.new_roboflow_handler(setmetatable(native_config({binding}),{
    __index=function()collectgarbage('collect')end
  })))
  fails('busy',function()return c:close()end)
  local fields=setmetatable({method='POST',content_type='application/json',target='/model/add'},{
    __index=function(_,key)
      collectgarbage('collect')
      if key=='body' then return '{"model_id":"'..string.rep('a',64)..'/1"}'end
    end
  })
  fails('model_failed',function()return h:handle(fields,transport())end)
  ok(h:handle(setmetatable({method='GET'},{
    __index=function(_,key)
      collectgarbage('collect')
      if key=='target' then return '/info?api_key='..string.rep('a',64)end
    end
  }),transport()))
  local closing=setmetatable({method='GET'},{
    __index=function(_,key)if key=='target' then ok(h:close());return '/info'end end
  })
  fails('invalid_argument',function()return h:handle(closing,transport())end)
  fails('invalid_argument',function()return core.new_roboflow_handler(native_config({binding,binding}))end)
  ok(c:close())
end
do
  local c,h,peer,calls
  calls=0
  c=ok(ailo.new_vision_rfdetr{source={local_path=path,progress=function()
    calls=calls+1
    ok(peer:cancel()) -- An idle peer must not cancel another context borrower.
    fails('busy',function()return c:close()end)
    fails('busy',function()return c:load()end)
    fails('busy',function()return h:close()end)
    collectgarbage('collect');return true
  end},lazy=true,backend='cpu',threads=1})
  h=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}}})
  peer=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}}})
  fails('busy',function()return c:close()end)
  local t=transport()
  local e=fails('model_failed',function()return h:handle({method='POST',target='/model/add',content_type='application/json',body='{"model_id":"fixture/1"}'},t)end)
  assert(calls>0 and e.info.completed and t.headers.status==500)
  assert(not table.concat(t.chunks):find(path,1,true))
  ok(peer:close());ok(h:close());ok(c:close())
end
do
  local marker={message='progress failure'}
  local c=ok(ailo.new_vision_rfdetr{source={local_path=path,progress=function()error(marker)end},lazy=true})
  local h=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}}})
  local e=fails('sink_failed',function()return h:handle({method='POST',target='/model/add',content_type='application/json',body='{"model_id":"fixture/1"}'},transport())end)
  assert(e.cause==marker);ok(h:close());ok(c:close())
end
do
  local c,h
  c=ok(ailo.new_vision_rfdetr{source={local_path=path,progress=function()ok(h:cancel());return true end},lazy=true})
  h=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}}})
  local t=transport()
  local e=fails('cancelled',function()return h:handle({method='POST',target='/model/add',content_type='application/json',body='{"model_id":"fixture/1"}'},t)end)
  assert(not e.info.started and not t.headers);ok(h:close());ok(c:close())
end
do
  local c=ok(ailo.new_vision_rfdetr{source={local_path=path},lazy=true})
  local h=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}}})
  c=nil;collectgarbage('collect');ok(h:handle({method='GET',target='/model/registry'},transport()));ok(h:close())
end
assert(os.remove(path));collectgarbage('collect')
print('Roboflow Lua lifecycle, callback causes, cancellation and model pins passed')
