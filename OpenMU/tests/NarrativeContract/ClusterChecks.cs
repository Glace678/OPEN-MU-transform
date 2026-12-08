using System.Net;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using MUnique.OpenMU.GameLogic.Narrative;
using static NarrativeContract.Program;

namespace NarrativeContract;

internal static class ClusterChecks
{
    public static async Task Run()
    {
        var w=new WorldChronicle(); var v=View("0","house",Guid.NewGuid(),Ana,Beren);
        w.Witnesses.Meet(v);
        w.Witnesses.WriteLetter(v,Ana,"secret-first"); w.Witnesses.WriteLetter(v,Beren,"secret-second");
        var a=StoryDirector.Step(w,v,"scene"); var a2=a with { Speaker="other", Evidence=["unrelated history"] };
        var shared = PromptBook.Build(w,v,a,"first input",65536,"shared",4096)!;
        var anotherWorld = new WorldChronicle { Lore = "The vanished ocean returns." };
        var other = PromptBook.Build(anotherWorld,v with { Now=v.Now.AddYears(1) },a2,"next input",
            65536,"shared",4096)!;
        Check(shared.Tier=="shared" && shared.Prefix==other.Prefix && shared.Hash==other.Hash &&
            shared.Suffix!=other.Suffix && !shared.Prefix.Contains("secret-first"),
            "Shared reference is identical across worlds, private input, events and time");
        var constrained=PromptBook.Build(w,v,a,"short input",8192,"shared",4096)!;
        Check(constrained.Tier!="shared","Small context never claims a threshold it could not fit");
        var p=PromptBook.Build(w,v,a,"你从哪来",4096)!; var q=PromptBook.Build(w,v with { Now=v.Now.AddDays(2), Character=Guid.NewGuid(), Neighbours=["1","2"] },a2,"different input",4096)!;
        Check(p.Hash==q.Hash && Encoding.UTF8.GetBytes(p.Prefix).SequenceEqual(Encoding.UTF8.GetBytes(q.Prefix)) && p.Suffix!=q.Suffix, "Stable prefix across roles, dictionary order, time and history");
        var huge=a with {Evidence=Enumerable.Repeat(new string('界',450),16).ToArray()};
        var tiny=PromptBook.Build(w,v,huge,new string('界',1000),4096)!;
        Check(Encoding.UTF8.GetByteCount(tiny.Prefix+tiny.Suffix)<=4096-830 && tiny.Facts<16,"Small context budgets actual serialized bytes");
        Check(PromptBook.Build(w,v,a,"",1024)==null,"Impossible window falls back");
        const string good="{\"act\":\"say\",\"line\":\"The seal rings twice.\",\"facts\":[0]}";
        Check(SpeechEnvelope.Parse("<think>discard</think>\n```json\n"+good+"\n```",1,false)?.Line=="The seal rings twice.", "Thinking and fences stripped");
        foreach(var bad in new[]{"<think>unfinished",good.Replace("[0]","[4]"),good.Replace("say","execute"),good.Replace("[0]","[0,0]"),good.Replace("say","escort"),good.Replace("\"act\":","\"reward\":3,\"act\":")})
            Check(SpeechEnvelope.Parse(bad,1,false)==null,"Reject invalid intent or fabricated facts");
        Check(SpeechEnvelope.Parse(good.Replace("\"facts\":", "\"proposal\":\"parley\",\"facts\":"),1,false)?.Proposal=="parley","Only enumerated commission proposals");
        var traces=new List<(string Route,string Body)>();
        using var client=new HttpClient(new Handler(async(req, ct)=>
        {
            var uri=req.RequestUri!.AbsolutePath; var body=await req.Content!.ReadAsStringAsync(ct);
            lock(traces) traces.Add((uri,body));
            if(uri=="/slow"){await Task.Delay(Timeout.Infinite,ct); throw new InvalidOperationException();}
            if(uri=="/bad")return Reply(JsonSerializer.Serialize(new { choices=new[]{new{message=new{content="{\"reward\":99}"}}} }));
            if(uri=="/actor")
            {
                var left=JsonSerializer.Serialize(new{choices=new[]{new{delta=new{content="<think>hidden</think>"+good[..18]}}}});
                var right=JsonSerializer.Serialize(new{choices=new[]{new{delta=new{content=good[18..]}}},usage=new{prompt_tokens=111,prompt_tokens_details=new{cached_tokens=75}}});
                return Reply("data: "+left+"\n\ndata: "+right+"\n\ndata: [DONE]\n","text/event-stream");
            }
            if(uri=="/scene") return Reply(JsonSerializer.Serialize(new{content=new[]{new{type="text",text=good}},usage=new{input_tokens=40,cache_read_input_tokens=60}}));
            return Reply(JsonSerializer.Serialize(new{candidates=new[]{new{content=new{parts=new[]{new{text=good}}}}},usageMetadata=new{promptTokenCount=87,cachedContentTokenCount=47}}));
        }));
        ModelRoute R(string name,string api,string[] roles,string cache="implicit")=>new(name,api,"https://fixture.invalid/"+name,name,roles,4096,name=="slow"?60:1000,Cache:cache);
        var cluster=new ModelCluster([R("slow","openai",["actor"]),R("actor","openai",["actor"],"openai"),R("scene","anthropic",["scene"],"anthropic")],client);
        // A timer can expire while a cold Windows runner is JIT-compiling before the caller samples task.IsCompleted.
        // Establish the actual happens-before relation: the transport entered, but the test has not released it.
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var heldClient = new HttpClient(new Handler(async (_, token) =>
        {
            entered.TrySetResult();
            await release.Task.WaitAsync(token);
            return Reply(JsonSerializer.Serialize(new { choices = new[] { new { message = new { content = good } } } }));
        }));
        var heldCluster = new ModelCluster([R("held","openai",["actor"]) with { TimeoutMs = 30000 }], heldClient);
        var held = heldCluster.PerformAsync(w,v,a with { Partner=null },"at the bell",default);
        try
        {
            await entered.Task.WaitAsync(TimeSpan.FromSeconds(10));
            Check(!held.IsCompleted,"The game caller returns while the model transport is explicitly held");
        }
        finally { release.TrySetResult(); }
        await held;
        // Independently exercise a real short timeout and failover, rather than relying on its wall-clock timing above.
        var performance=await cluster.PerformAsync(w,v,a,"at the bell",default);
        Check(performance.Text.Contains("Beren ·") && performance.Text.Contains("rings twice") && traces.Count==3,"Finite scene, slow primary -> heterogeneous fallback -> one reply");
        Check(traces.All(t=>!t.Body.Contains("secret-first") && !t.Body.Contains("secret-second")),"No private letters forwarded into either scene prompt");
        Check(traces.Any(t=>t.Route=="/actor" && t.Body.Contains("prompt_cache_key")) && traces.Last().Body.Contains("cache_control"),"Adapter cache controls");
        var gem=R("gem","gemini",["*"],"gemini") with {CachedHash=p.Hash,CachedContent="cachedContents/example"};
        var answer=await new ProviderTransport(client).InvokeAsync(gem,p,default);
        Check(answer.Input==87 && answer.Cached==47 && traces.Last().Body.Contains("cachedContents/example"),"Gemini explicit cache identity and real usage");
        var changed=p with {Hash="bad"};
        await new ProviderTransport(client).InvokeAsync(gem,changed,default); Check(!traces.Last().Body.Contains("cachedContents/example"),"Never reuse cached handle for altered prefix");
        var solo=new ModelCluster([R("bad","openai",["*"])],client); int before=traces.Count;
        for(int i=0;i<3;i++) Check((await solo.PerformAsync(w,v,a with { Partner=null },"",default)).Text==a.Text,"Local fallback on invalid provider");
        Check(traces.Count-before==2,"Open circuit bypasses third failure");
        Check((await new ModelCluster([],client).PerformAsync(w,v,a with {Partner=null},"",default)).Text==a.Text,"No providers required");
        var noRoutes = new ModelCluster([],client);
        Check((await noRoutes.PerformAsync(w,v,a with { Role="companion", Partner=null, PublicScene=false },"hold",default)).Act=="hold" &&
            (await noRoutes.PerformAsync(w,v,a with { Role="actor", Partner=null },"hold",default)).Act=="say","Offline companion order survives provider loss; ordinary actors gain no ability");
        var all=await Task.WhenAll(Enumerable.Range(0,30).Select(_=>cluster.PerformAsync(w,v,a with {Partner=null},"",default)));
        Check(all.Length==30 && all.All(x=>x.Text.Length>0),"Bounded concurrent scenes complete");
    }

    private static HttpResponseMessage Reply(string body,string type="application/json")=>new(HttpStatusCode.OK){Content=new StreamContent(new Fragments(Encoding.UTF8.GetBytes(body))){Headers={ ContentType=new(type) }}};
    private sealed class Handler(Func<HttpRequestMessage,CancellationToken,Task<HttpResponseMessage>> f):HttpMessageHandler
    { protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r,CancellationToken t)=>f(r,t); }
    private sealed class Fragments(byte[] b):MemoryStream(b)
    { public override ValueTask<int> ReadAsync(Memory<byte> buffer,CancellationToken token=default)=>base.ReadAsync(buffer[..Math.Min(buffer.Length,7)],token); }
}
