local ailo=require('ailo')
local root,backend=assert(arg[1]),assert(arg[2])
local function ok(value,err) assert(value,err and (err.code..': '..err.message));return value end
local function read(path)
  local f=assert(io.open(path,'rb'));local bytes=assert(f:read('a'));assert(f:close());return bytes
end
local function fails(code,fn)
  local value,err=fn();assert(value==nil and err and err.code==code,tostring(err and err.code))
end
for _,variant in ipairs{'nano','seg-nano'} do
  local reference=root..'/'..variant..'-reference/'
  local lines=read(reference..'reference.txt')
  local width,height,queries,classes,mw,mh,count=lines:match('^(%d+) (%d+) (%d+) (%d+) (%d+) (%d+) (%d+)')
  width,height,mw,count=tonumber(width),tonumber(height),tonumber(mw),tonumber(count)
  local png=read(reference..'source.png')
  local model=root..'/'..variant..'-f16.gguf'
  local context=ok(ailo.new_vision_rfdetr{source={local_path=model},backend=backend,threads=2,lazy=true})
  assert(ok(context:capabilities()):find('"loaded":false',1,true))
  local result=ok(context:detect(png,{masks=mw>0}))
  assert(result.width==width and result.height==height and #result.detections==count)
  local masks=mw>0 and read(reference..'selected.masks') or ''
  local offset=0
  for id,score,x1,y1,x2,y2,name in lines:gmatch('\n(%d+) (%S+) (%S+) (%S+) (%S+) (%S+) "([^"]*)"') do
    local found
    for _,d in ipairs(result.detections)do if d.class_id==tonumber(id)then found=d;break end end
    assert(found and found.class_name==name and math.abs(found.confidence-tonumber(score))<=0.005)
    x1,y1,x2,y2=tonumber(x1),tonumber(y1),tonumber(x2),tonumber(y2)
    local intersection=math.max(0,math.min(x2,found.x2)-math.max(x1,found.x1))*math.max(0,math.min(y2,found.y2)-math.max(y1,found.y1))
    local union=(x2-x1)*(y2-y1)+(found.x2-found.x1)*(found.y2-found.y1)-intersection
    assert(intersection/union>=0.98)
    if mw>0 then
      assert(found.mask_width==width and found.mask_height==height and found.mask_stride==width and #found.mask==width*height)
      local both,either=0,0
      for p=1,#found.mask do
        local byte=found.mask:byte(p);assert(byte==0 or byte==255)
        local a,b=byte~=0,masks:byte(offset+p)~=0
        if a and b then both=both+1 end
        if a or b then either=either+1 end
      end
      assert(either==0 or both/either>=0.97);offset=offset+#found.mask
    else assert(found.mask==nil) end
  end
  local filtered=ok(context:detect(png,{class_ids={18},max_results=1}))
  assert(#filtered.detections==1 and filtered.detections[1].class_name=='dog' and filtered.detections[1].mask==nil)
  local empty=ok(context:detect(png,{score_threshold=1}))
  assert(empty.width==width and empty.height==height and #empty.detections==0)
  if mw==0 then fails('unsupported',function()return context:detect(png,{masks=true})end)end
  assert(ok(context:capabilities()):find('"actual_backend":"'..backend..'"',1,true))
  ok(context:close());collectgarbage('collect')
  assert(result.detections[1].class_name and (mw==0 or #result.detections[1].mask==width*height))
  if variant=='nano' and backend=='cpu' then
    local toggle=_ailo_fail_allocations
    local fail_result=ok(ailo.new_vision_rfdetr{source={local_path=model,progress=function(p)
      if p.total>0 then toggle(true)end;return true
    end},backend='cpu',threads=2,lazy=true})
    local succeeded=pcall(function()fail_result:detect(png)end)
    toggle(false);assert(not succeeded)
    collectgarbage('collect')
    assert(ok(fail_result:capabilities()):find('"loaded":true',1,true))
    assert(#ok(fail_result:detect(png)).detections==count)
    ok(fail_result:close())
  end
end
collectgarbage('collect')
