local ailo=require('ailo')
local root=arg[1]
local function ok(v,e)assert(v,e and (e.code..': '..e.message));return v end
local function fails(code,fn)local v,e=fn();assert(not v and e.code==code,tostring(e and e.code))end
local path=root and root~='' and root..'/yolo26n.mnn' or 'fixture.mnn'
local c=ok(ailo.new_vision_yolo26{source={local_path=path},lazy=true,backend='cpu',threads=2})
local rf=ok(ailo.new_vision_rfdetr{source={local_path='fixture.gguf'},lazy=true})
local h=ok(ailo.new_roboflow_handler{models={{model_id='nano/1',context=c},{model_id='rf/1',context=rf}}})
local function request(method,target,body,content_type,status)
  local t={chunks={}}
  function t:begin(headers)
    assert(headers.status==status)
    fails('busy',function()return c:close()end)
    fails('busy',function()return h:close()end)
  end
  function t:write(chunk)assert(#chunk<=4096);self.chunks[#self.chunks+1]=chunk end
  function t:finish()self.finished=true end
  function t:abort()error('unexpected abort')end
  local info=ok(h:handle({method=method,target=target,body=body,content_type=content_type},t))
  assert(info.completed and t.finished)
  return table.concat(t.chunks)
end
assert(not ok(c:info()).loaded)
local registry=request('GET','/model/registry',nil,nil,200)
assert(not registry:find('nano/1',1,true))
fails('invalid_argument',function()return c:detect('image',{masks=true})end)
if root and root~='' then
  local f=assert(io.open(root..'/dog.png','rb'))
  local bytes=assert(f:read('a'));assert(f:close())
  local result=ok(c:detect(bytes,{score_threshold=.35,class_ids={16}}))
  assert(#result.detections==1 and result.detections[1].class_name=='dog')
  local info=ok(c:info())
  assert(info.loaded and info.actual_backend=='cpu' and info.input_width==640 and info.class_count==80)
  local body=request('POST','/nano/1?confidence=35',bytes,'image/png',200)
  assert(body:find('"class":"dog"',1,true))
  request('POST','/model/clear','{}','application/json',200)
  assert(not ok(c:info()).loaded)
end
ok(h:close());ok(rf:close());ok(c:close())
fails('invalid_argument',function()return c:info()end)
print('YOLO26 Lua detection and mixed Roboflow model ownership passed')
