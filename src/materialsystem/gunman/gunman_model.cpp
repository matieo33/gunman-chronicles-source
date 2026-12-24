// GunmanModel: a shader for what Source's own shaders cannot do with GoldSrc's models. See MODEL_PORTING.md.
//
//	$chrome 1		the texture reflects: its coordinates follow the view (texture flag 2)
//	$flatshade 1	evenly lit, whatever the normal (texture flag 1)
//	$additive 1		not lit, added to the picture (render mode 5)
//	$glowshell 1	the shell of render effect 19. Colour: colour modulation. Distance: alpha modulation * 255 * 0.05 units
//	$shellwidth, $shellheight	size of the texture that this part of the model wears without the shell
//
// Addresses: retail hw.dll.
#include "shaderlib/cshader.h"
#include "shaderlib/BaseShader.h"
#include "mathlib/vmatrix.h"
#include "gunman_model_vs20.inc"
#include "gunman_model_ps20b.inc"

const int kFirstConstant = VERTEX_SHADER_SHADER_SPECIFIC_CONST_0;

BEGIN_SHADER( GunmanModel, "GoldSrc's chrome, flat shading and glow shell for studio models" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( CHROME, SHADER_PARAM_TYPE_BOOL, "0", "texture coordinates follow the view" )
		SHADER_PARAM( FLATSHADE, SHADER_PARAM_TYPE_BOOL, "0", "even light, whatever the normal" )
		SHADER_PARAM( GLOWSHELL, SHADER_PARAM_TYPE_BOOL, "0", "render effect 19" )
		SHADER_PARAM( SHELLWIDTH, SHADER_PARAM_TYPE_FLOAT, "64", "width of the texture below the shell" )
		SHADER_PARAM( SHELLHEIGHT, SHADER_PARAM_TYPE_FLOAT, "64", "height of the texture below the shell" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[CHROME]->IsDefined() ) params[CHROME]->SetIntValue( 0 );
		if ( !params[FLATSHADE]->IsDefined() ) params[FLATSHADE]->SetIntValue( 0 );
		if ( !params[GLOWSHELL]->IsDefined() ) params[GLOWSHELL]->SetIntValue( 0 );
		if ( !params[SHELLWIDTH]->IsDefined() ) params[SHELLWIDTH]->SetFloatValue( 64 );
		if ( !params[SHELLHEIGHT]->IsDefined() ) params[SHELLHEIGHT]->SetFloatValue( 64 );
		if ( params[GLOWSHELL]->GetIntValue() )
			SET_FLAGS( MATERIAL_VAR_ADDITIVE );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		if ( !IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ) )
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );
	}

	SHADER_FALLBACK
	{
		return g_pHardwareConfig->GetDXSupportLevel() < 90 ? "VertexLitGeneric" : 0;
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE, params[GLOWSHELL]->GetIntValue() ? 0 : TEXTUREFLAGS_SRGB );
	}

	SHADER_DRAW
	{
		const bool shell = params[GLOWSHELL]->GetIntValue() != 0;
		const bool chrome = shell || params[CHROME]->GetIntValue() != 0;
		const bool additive = IS_FLAG_SET( MATERIAL_VAR_ADDITIVE );
		const bool alphaTest = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST );
		const bool opaque = !additive && !alphaTest && !IsAlphaModulating() && !IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );

		SHADOW_STATE
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			// The original adds colours as they are on the screen. The shell does the same; other additive materials follow
			// Source's own ones on the same model.
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, !shell );
			pShaderShadow->EnableSRGBWrite( !shell );
			pShaderShadow->EnableAlphaTest( alphaTest );
			if ( shell )
			{
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				pShaderShadow->EnableDepthWrites( false );
			}
			else
				SetDefaultBlendingShadowState( BASETEXTURE, true );
			pShaderShadow->EnableAlphaWrites( opaque );

			int size = 2;
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED, 1, &size, 0 );
			const int light = additive ? 0 : params[FLATSHADE]->GetIntValue() ? 2 : 1;
			pShaderShadow->SetVertexShader( "gunman_model_vs20", gunman_model_vs20::CHROME * chrome + gunman_model_vs20::LIGHTING * light );
			pShaderShadow->SetPixelShader( "gunman_model_ps20b", 0 );
			if ( additive )
				FogToBlack();
			else
				DefaultFog();
		}
		DYNAMIC_STATE
		{
			if ( pShaderAPI->InFlashlightMode() )		// Source draws the model again for each projected light; not supported
			{
				Draw( false );
				return;
			}
			if ( params[BASETEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			LightState_t light = { 0, false, false };
			if ( !additive )
			{
				pShaderAPI->GetDX9LightState( &light );
				pShaderAPI->SetVertexShaderStateAmbientLightCube();
			}

			float c[3][4] = {};
			VMatrix view;
			pShaderAPI->GetMatrix( MATERIAL_VIEW, view.m[0] );
			for ( int i = 0; i < 3; i++ )
				c[1][i] = view.m[i][0];
			c[1][3] = light.HasDynamicLight();

			float color[4] = { 1, 1, 1, 1 };
			ComputeModulationColor( color );
			if ( shell )
			{
				// 1006ECC4: the texture turns as if seen from a point that circles far away. r_glowshellfreq is 2.2.
				const double t = 2.2 * pShaderAPI->CurrentTime();
				c[0][0] = cos( t ) * 4000.0;
				c[0][1] = sin( t ) * 4000.0;
				c[0][2] = cos( t * 0.33 ) * 4000.0;
				c[0][3] = GetAlpha() * 255.0f * 0.05f;			// 1006EBCB
				c[2][0] = 1.0f / params[SHELLWIDTH]->GetFloatValue();	// 100737BB: not the size of the shell's own texture
				c[2][1] = 1.0f / params[SHELLHEIGHT]->GetFloatValue();
				color[3] = 1.0f;								// 1006ED26
			}
			else
			{
				pShaderAPI->GetWorldSpaceCameraPosition( c[0] );
				c[0][3] = -1.0f;
				ITexture *texture = params[BASETEXTURE]->IsTexture() ? params[BASETEXTURE]->GetTextureValue() : NULL;
				c[2][0] = 1.0f / ( texture ? texture->GetMappingWidth() : 64 );
				c[2][1] = 1.0f / ( texture ? texture->GetMappingHeight() : 64 );
				for ( int i = 0; i < 3; i++ )
					color[i] = color[i] > 1.0f ? color[i] : GammaToLinear( color[i] );
			}
			pShaderAPI->SetVertexShaderConstant( kFirstConstant, c[0], 3 );
			pShaderAPI->SetPixelShaderConstant( 1, color );		// PSREG_DIFFUSE_MODULATION

			float eye[4] = {};
			pShaderAPI->GetWorldSpaceCameraPosition( eye );
			pShaderAPI->SetPixelShaderConstant( 11, eye );		// PSREG_EYEPOS_SPEC_EXPONENT
			pShaderAPI->SetPixelShaderFogParams( 12 );			// PSREG_FOG_PARAMS

			const bool waterFog = pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z;
			pShaderAPI->SetVertexShaderIndex( gunman_model_vs20::COMPRESSED_VERTS * (int)vertexCompression +
				gunman_model_vs20::SKINNING * ( pShaderAPI->GetCurrentNumBones() > 0 ) +
				gunman_model_vs20::NUM_LIGHTS * light.m_nNumLights + gunman_model_vs20::DOWATERFOG * waterFog );
			pShaderAPI->SetPixelShaderIndex( gunman_model_ps20b::PIXELFOGTYPE * pShaderAPI->GetPixelFogCombo() +
				gunman_model_ps20b::WRITEWATERFOGTODESTALPHA * ( opaque && waterFog ) +
				gunman_model_ps20b::WRITE_DEPTH_TO_DESTALPHA * ( opaque && !waterFog && pShaderAPI->ShouldWriteDepthToDestAlpha() ) );
		}
		Draw();
	}
END_SHADER
