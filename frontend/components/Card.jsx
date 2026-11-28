import React from 'react'

const Card = ({ params }) => {
  return (
    <>
        <div>{params.name}</div>
        <img src={params.image_uri} alt={params.name}></img>
    </>
  )
}

export default Card