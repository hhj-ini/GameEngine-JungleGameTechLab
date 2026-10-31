#include "EnginePCH.h"
#include "DecalRenderer.h"
#include "RenderCommand.h"
#include "RenderResourceManager.h"
#include "Render/Material.h"
#include "Engine/Scene.h"
#include "Components/DecalComponent.h"

#include <algorithm>

bool FDecalRenderer::Init()
{
	Shader = FRenderResourceManager::GetShaderProgram("Resources/Shader/DecalShader.hlsl");
	if (!Shader)
	{
		HTR_LOG(Error, "[Decal] shader not found");
		return false;
	}

	ConstantBuffer = RenderCommand::CreateConstantBuffer(sizeof(FDecalConstants));

	PipelineState.Shader = Shader;
	PipelineState.Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	PipelineState.RasterizerState = ERasterizerState::DecalDepthBias;
	PipelineState.DepthStencilState = EDepthStencilState::ReadOnly;
	PipelineState.BlendState = EBlendState::AlphaBlend;

	return true;
}

void FDecalRenderer::EnsureTriangleIndexCapacity(uint32 Count)
{
	if (TriangleIndexBuffer && Count <= TriangleIndexCapacity)
	{
		return;
	}

	uint32 NewCapacity = std::max(TriangleIndexCapacity, 3072u);
	while (NewCapacity < Count)
	{
		NewCapacity *= 2;
	}
	TriangleIndexBuffer = RenderCommand::CreateDynamicIndexBuffer(NewCapacity);
	TriangleIndexCapacity = TriangleIndexBuffer ? NewCapacity : 0;
}

void FDecalRenderer::OnRender(const FScene& Scene, const FMatrix& ViewProjection)
{
	if (Scene.Decals.IsEmpty())
	{
		return;
	}

	SortedDecals = Scene.Decals;
	std::stable_sort(SortedDecals.begin(), SortedDecals.end(),
		[](const UDecalComponent* A, const UDecalComponent* B) { return A->GetSortOrder() < B->GetSortOrder(); });

	FDecalConstants Constants;
	Constants.ViewProjection = ViewProjection;

	bool bPipelineBound = false;
	for (UDecalComponent* Decal : SortedDecals)
	{
		UMaterial* Material = Decal->GetDecalMaterial();
		if (!Material || Material->Textures.IsEmpty() || !Material->Textures[0])
		{
			continue;
		}

		Receivers.Reset();
		Scene.GatherDecalReceivers(*Decal, Receivers);
		if (Receivers.IsEmpty())
		{
			continue;
		}

		if (!bPipelineBound)
		{
			RenderCommand::BindPipelineState(PipelineState);
			RenderCommand::BindSamplerState(0, ESamplerState::LinearClamp, EShaderBindFlagBits::Pixel);
			RenderCommand::BindConstantBuffer(0, ConstantBuffer.get(), EShaderBindFlagBits::Vertex | EShaderBindFlagBits::Pixel);
			bPipelineBound = true;
		}

		RenderCommand::BindShaderResource(0, Material->Textures[0], EShaderBindFlagBits::Pixel);

		const FVector4 ComponentColor(Decal->GetDecalColor());
		Constants.DecalColor = FVector4(
			Material->BaseColor.X * ComponentColor.X,
			Material->BaseColor.Y * ComponentColor.Y,
			Material->BaseColor.Z * ComponentColor.Z,
			Material->BaseColor.W * ComponentColor.W);
		Constants.DecalVP = Decal->GetDecalViewProjection();
		Constants.FadeAlpha = Decal->GetFadeAlpha();
		Constants.bAdditive = 0.0f;

		for (FPrimitiveSceneProxy* Receiver : Receivers)
		{
			UStaticMesh* Mesh = Receiver->GetComponent()->GetRenderMesh();

			Constants.World = Receiver->GetLocalToWorld();
			RenderCommand::UpdateBufferData(ConstantBuffer.get(), &Constants, sizeof(Constants));
			RenderCommand::BindVertexBuffer(Mesh->GetVertexBuffer(0));

			// OBBTree로 데칼과 겹치는 삼각형만 골라 그린다. 삼각형 BVH가 없는 메시는 통째로 그린다.
			TriangleIndices.Reset();
			if (FScene::GatherDecalTriangles(*Decal, *Receiver, TriangleIndices))
			{
				if (TriangleIndices.IsEmpty())
				{
					continue;
				}
				const uint32 IndexCount = static_cast<uint32>(TriangleIndices.Num());
				EnsureTriangleIndexCapacity(IndexCount);
				if (!TriangleIndexBuffer)
				{
					continue;
				}
				RenderCommand::UpdateBufferData(TriangleIndexBuffer.get(), TriangleIndices.GetData(), sizeof(uint32) * IndexCount);
				RenderCommand::BindIndexBuffer(TriangleIndexBuffer.get());
				RenderCommand::DrawIndexed(IndexCount);
			}
			else
			{
				FIndexBuffer* IndexBuffer = Mesh->GetIndexBuffer(0);
				RenderCommand::BindIndexBuffer(IndexBuffer);
				RenderCommand::DrawIndexed(IndexBuffer->GetIndexCount());
			}
		}
	}

	if (bPipelineBound)
	{
		RenderCommand::UnbindShaderResource(0, EShaderBindFlagBits::Pixel);
		RenderCommand::SetBlendState(EBlendState::Opaque);
		RenderCommand::SetDepthStencilState(EDepthStencilState::Default);
		RenderCommand::SetRasterizerState(ERasterizerState::SolidBack);
	}
}
